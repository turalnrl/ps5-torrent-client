#include "metainfo.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

typedef struct parser {
    const uint8_t *data;
    size_t size;
    size_t pos;
    unsigned depth;
} parser;

typedef struct span { size_t start, end; } span;

static int parse_string(parser *p, span *value) {
    size_t n = 0, digits = 0;
    if (p->pos >= p->size || p->data[p->pos] < '0' || p->data[p->pos] > '9') return -1;
    while (p->pos < p->size && p->data[p->pos] >= '0' && p->data[p->pos] <= '9') {
        unsigned d = (unsigned)(p->data[p->pos++] - '0');
        if (n > (SIZE_MAX - d) / 10) return -1;
        n = n * 10 + d;
        ++digits;
    }
    if (!digits || p->pos >= p->size || p->data[p->pos++] != ':' || n > p->size - p->pos) return -1;
    value->start = p->pos;
    value->end = p->pos + n;
    p->pos += n;
    return 0;
}

static int parse_integer(parser *p, int64_t *out) {
    int negative = 0;
    uint64_t value = 0;
    if (p->pos >= p->size || p->data[p->pos++] != 'i') return -1;
    if (p->pos < p->size && p->data[p->pos] == '-') { negative = 1; ++p->pos; }
    if (p->pos >= p->size || p->data[p->pos] < '0' || p->data[p->pos] > '9') return -1;
    if (p->data[p->pos] == '0' && p->pos + 1 < p->size && p->data[p->pos + 1] != 'e') return -1;
    while (p->pos < p->size && p->data[p->pos] >= '0' && p->data[p->pos] <= '9') {
        unsigned d = (unsigned)(p->data[p->pos++] - '0');
        if (value > (UINT64_MAX - d) / 10) return -1;
        value = value * 10 + d;
    }
    if (p->pos >= p->size || p->data[p->pos++] != 'e') return -1;
    if ((!negative && value > INT64_MAX) || (negative && value > (uint64_t)INT64_MAX + 1)) return -1;
    *out = negative ? (value == (uint64_t)INT64_MAX + 1 ? INT64_MIN : -(int64_t)value) : (int64_t)value;
    return 0;
}

static int skip_value(parser *p, span *whole) {
    size_t start = p->pos;
    uint8_t c;
    if (p->depth++ > 64 || p->pos >= p->size) return -1;
    c = p->data[p->pos];
    if (c >= '0' && c <= '9') {
        span s;
        if (parse_string(p, &s)) return -1;
    } else if (c == 'i') {
        int64_t v;
        if (parse_integer(p, &v)) return -1;
    } else if (c == 'l' || c == 'd') {
        uint8_t end = c == 'l' ? 'e' : 'e';
        ++p->pos;
        while (p->pos < p->size && p->data[p->pos] != end) {
            if (c == 'd') {
                span key;
                if (parse_string(p, &key)) return -1;
            }
            if (skip_value(p, NULL)) return -1;
        }
        if (p->pos >= p->size || p->data[p->pos++] != end) return -1;
    } else return -1;
    --p->depth;
    if (whole) { whole->start = start; whole->end = p->pos; }
    return 0;
}

static int key_is(const uint8_t *d, span key, const char *s) {
    size_t n = strlen(s);
    return key.end - key.start == n && memcmp(d + key.start, s, n) == 0;
}

static int copy_name(const uint8_t *d, span s, char out[PS5TC_METAINFO_NAME_MAX + 1]) {
    size_t n = s.end - s.start;
    size_t i;
    if (!n || n > PS5TC_METAINFO_NAME_MAX || memchr(d + s.start, 0, n)) return -1;
    if (memchr(d + s.start, '/', n) || memchr(d + s.start, '\\', n) ||
        (d[s.start] == '.' && (n == 1 || (n == 2 && d[s.start + 1] == '.')))) return -1;
    for (i = s.start; i < s.end; ++i) {
        if (d[i] < 0x20 || d[i] == 0x7f || d[i] == ':') return -1;
    }
    memcpy(out, d + s.start, n);
    out[n] = '\0';
    return 0;
}

static int valid_path_component(const uint8_t *data, span value) {
    size_t i, length = value.end - value.start;
    if (length == 0 || length > PS5TC_METAINFO_NAME_MAX ||
        memchr(data + value.start, 0, length) ||
        (length == 1 && data[value.start] == '.') ||
        (length == 2 && data[value.start] == '.' && data[value.start + 1] == '.'))
        return 0;
    for (i = value.start; i < value.end; ++i) {
        uint8_t ch = data[i];
        if (ch < 0x20 || ch == 0x7f || ch == '/' || ch == '\\' || ch == ':')
            return 0;
    }
    return 1;
}

static int append_path_component(char *out, size_t capacity, size_t *used,
                                 const uint8_t *data, span value) {
    size_t length = value.end - value.start;
    size_t extra = length + (*used != 0 ? 1U : 0U);
    if (!out) return 0;
    if (*used >= capacity || extra > capacity - *used - 1U) return -1;
    if (*used != 0) out[(*used)++] = '/';
    memcpy(out + *used, data + value.start, length);
    *used += length;
    out[*used] = '\0';
    return 0;
}

static int parse_path_list(parser *p, const char *root,
                           char *out, size_t capacity) {
    size_t used = 0;
    size_t count = 0;
    if (p->pos >= p->size || p->data[p->pos++] != 'l') return -1;
    if (out) {
        size_t i, root_length;
        if (!root || !root[0] || strlen(root) >= capacity) return -1;
        root_length = strlen(root);
        if ((root_length == 1 && root[0] == '.') ||
            (root_length == 2 && root[0] == '.' && root[1] == '.')) return -1;
        for (i = 0; i < root_length; ++i) {
            unsigned char ch = (unsigned char)root[i];
            if (ch < 0x20 || ch == 0x7f || ch == '/' || ch == '\\' || ch == ':')
                return -1;
        }
        memcpy(out, root, root_length + 1);
        used = root_length;
    }
    while (p->pos < p->size && p->data[p->pos] != 'e') {
        span component;
        if (parse_string(p, &component) != 0 ||
            !valid_path_component(p->data, component) ||
            append_path_component(out, capacity, &used,
                                  p->data, component) != 0)
            return -1;
        ++count;
    }
    if (p->pos >= p->size || p->data[p->pos++] != 'e' || count == 0)
        return -1;
    return 0;
}

static int parse_file_entry(parser *p, const char *root,
                            char *relative_path, size_t path_capacity,
                            uint64_t *file_length) {
    int have_length = 0;
    int have_path = 0;
    int have_utf8_path = 0;
    uint64_t length = 0;
    char path[PS5TC_METAINFO_PATH_MAX];
    if (p->pos >= p->size || p->data[p->pos++] != 'd') return -1;
    while (p->pos < p->size && p->data[p->pos] != 'e') {
        span key;
        if (parse_string(p, &key) != 0) return -1;
        if (key_is(p->data, key, "length")) {
            int64_t value;
            if (have_length || parse_integer(p, &value) != 0 || value < 0)
                return -1;
            length = (uint64_t)value;
            have_length = 1;
        } else if (key_is(p->data, key, "path")) {
            parser path_parser = *p;
            if (parse_path_list(&path_parser, root, root ? path : NULL,
                                root ? sizeof(path) : 0) != 0)
                return -1;
            p->pos = path_parser.pos;
            have_path = 1;
            if (root && !have_utf8_path) {
                if (strlen(path) + 1 > path_capacity) return -1;
                memcpy(relative_path, path, strlen(path) + 1);
            }
        } else if (key_is(p->data, key, "path.utf-8")) {
            parser path_parser = *p;
            if (parse_path_list(&path_parser, root, root ? path : NULL,
                                root ? sizeof(path) : 0) != 0)
                return -1;
            p->pos = path_parser.pos;
            have_path = 1;
            have_utf8_path = 1;
            if (root) {
                if (strlen(path) + 1 > path_capacity) return -1;
                memcpy(relative_path, path, strlen(path) + 1);
            }
        } else if (skip_value(p, NULL) != 0) {
            return -1;
        }
    }
    if (p->pos >= p->size || p->data[p->pos++] != 'e' ||
        !have_length || !have_path)
        return -1;
    if (file_length) *file_length = length;
    return 0;
}

/* Compact SHA-1 implementation; hashes the exact bencoded info dictionary bytes. */
static uint32_t rol(uint32_t x, unsigned n) { return (x << n) | (x >> (32 - n)); }
static void sha1(const uint8_t *data, size_t len, uint8_t out[20]) {
    uint32_t h0=0x67452301U,h1=0xEFCDAB89U,h2=0x98BADCFEU,h3=0x10325476U,h4=0xC3D2E1F0U;
    uint64_t bits=(uint64_t)len*8U; size_t blocks=(len+9+63)/64, b;
    for (b=0;b<blocks;b++) {
        uint32_t w[80],a,c,d,e,f,k,bb; uint8_t chunk[64]; size_t i;
        size_t off=b*64, rem=off<len?len-off:0; if(rem>64) rem=64;
        memset(chunk,0,64); if(rem) memcpy(chunk,data+off,rem);
        if(off<=len && len<off+64) chunk[len-off]=0x80;
        if(b==blocks-1) for(i=0;i<8;i++) chunk[63-i]=(uint8_t)(bits>>(i*8));
        for(i=0;i<16;i++) w[i]=((uint32_t)chunk[i*4]<<24)|((uint32_t)chunk[i*4+1]<<16)|((uint32_t)chunk[i*4+2]<<8)|chunk[i*4+3];
        for(i=16;i<80;i++) w[i]=rol(w[i-3]^w[i-8]^w[i-14]^w[i-16],1);
        a=h0;bb=h1;c=h2;d=h3;e=h4;
        for(i=0;i<80;i++) {
            if(i<20){f=(bb&c)|((~bb)&d);k=0x5A827999U;}
            else if(i<40){f=bb^c^d;k=0x6ED9EBA1U;}
            else if(i<60){f=(bb&c)|(bb&d)|(c&d);k=0x8F1BBCDCU;}
            else{f=bb^c^d;k=0xCA62C1D6U;}
            {uint32_t t=rol(a,5)+f+e+k+w[i];e=d;d=c;c=rol(bb,30);bb=a;a=t;}
        }
        h0+=a;h1+=bb;h2+=c;h3+=d;h4+=e;
    }
    {uint32_t h[5]={h0,h1,h2,h3,h4};size_t i,j;for(i=0;i<5;i++)for(j=0;j<4;j++)out[i*4+j]=(uint8_t)(h[i]>>(24-j*8));}
}

static int parse_info(const uint8_t *d, span info, ps5tc_metainfo *out) {
    parser p;
    int have_name=0, have_piece=0, have_pieces=0, have_size=0;
    p.data=d; p.size=info.end; p.pos=info.start; p.depth=0;
    if(p.pos>=p.size || d[p.pos++]!='d') return -1;
    while(p.pos<p.size && d[p.pos]!='e') {
        span key, val;
        int64_t iv;
        if(parse_string(&p,&key)!=0) return -1;
        if(key_is(d,key,"name") || key_is(d,key,"name.utf-8")) {
            if(parse_string(&p,&val)!=0) return -1;
            if(copy_name(d,val,out->name)!=0) return -1;
            have_name=1;
        } else if(key_is(d,key,"piece length")) {
            if(parse_integer(&p,&iv)!=0 || iv<=0) return -1;
            out->piece_length=(uint64_t)iv; have_piece=1;
        } else if(key_is(d,key,"pieces")) {
            if(parse_string(&p,&val)!=0 || ((val.end-val.start)%20)!=0) return -1;
            out->piece_count=(val.end-val.start)/20; out->piece_hashes=d+val.start; have_pieces=1;
        } else if(key_is(d,key,"length")) {
            if(have_size) return -1;
            if(parse_integer(&p,&iv)!=0 || iv<0) return -1;
            out->total_length=(uint64_t)iv; have_size=1;
        } else if(key_is(d,key,"files")) {
            span list; parser q;
            if(have_size) return -1;
            if(skip_value(&p,&list)!=0 || d[list.start]!='l') return -1;
            q.data=d; q.size=list.end; q.pos=list.start+1; q.depth=0;
            out->is_multi_file=1; out->total_length=0;
            out->file_list_data=d+list.start;
            out->file_list_size=list.end-list.start;
            while(q.pos<list.end && d[q.pos]!='e') {
                parser fp; uint64_t file_length=0;
                fp.data=d; fp.size=list.end; fp.pos=q.pos; fp.depth=0;
                if(parse_file_entry(&fp,NULL,NULL,0,&file_length)!=0 ||
                   UINT64_MAX-out->total_length<file_length) return -1;
                out->total_length+=file_length;
                ++out->file_count;
                q.pos=fp.pos;
            }
            if(q.pos>=list.end || d[q.pos++]!='e' || out->file_count==0) return -1;
            have_size=1;
        } else if(skip_value(&p,NULL)!=0) return -1;
    }
    if(p.pos>=info.end || d[p.pos++]!='e') return -1;
    if(!have_name || !have_piece || !have_pieces || !have_size) return -1;
    if (!out->is_multi_file) out->file_count = 1;
    /* The number of piece hashes must match the content size. */
    if(out->piece_count != out->total_length/out->piece_length +
                           (out->total_length%out->piece_length!=0)) return -1;
    return 0;
}

size_t ps5tc_metainfo_file_count(const ps5tc_metainfo *info) {
    return info ? info->file_count : 0;
}

int ps5tc_metainfo_file(const ps5tc_metainfo *info, size_t file_index,
                        char *relative_path, size_t path_capacity,
                        uint64_t *file_length) {
    parser p;
    size_t index;
    uint64_t length = 0;
    if (!info || !relative_path || path_capacity == 0 || !file_length ||
        file_index >= info->file_count)
        return -1;
    relative_path[0] = '\0';
    if (!info->is_multi_file) {
        size_t name_length = strlen(info->name);
        if (file_index != 0 || name_length + 1 > path_capacity ||
            !name_length)
            return -1;
        memcpy(relative_path, info->name, name_length + 1);
        *file_length = info->total_length;
        return 0;
    }
    if (!info->file_list_data || info->file_list_size < 2 ||
        info->file_list_data[0] != 'l')
        return -1;
    p.data = info->file_list_data;
    p.size = info->file_list_size;
    p.pos = 1;
    p.depth = 0;
    for (index = 0; index <= file_index; ++index) {
        if (p.pos >= p.size || p.data[p.pos] == 'e') return -1;
        if (index == file_index) {
            if (parse_file_entry(&p, info->name, relative_path,
                                 path_capacity, &length) != 0)
                return -1;
        } else if (parse_file_entry(&p, NULL, NULL, 0, NULL) != 0) {
            return -1;
        }
    }
    if (file_index + 1 == info->file_count &&
        (p.pos >= p.size || p.data[p.pos] != 'e')) return -1;
    *file_length = length;
    return 0;
}

static int copy_announce_url(const uint8_t *data, span value,
                             char out[PS5TC_METAINFO_ANNOUNCE_MAX]) {
    size_t length = value.end - value.start;
    if (length == 0 || length >= PS5TC_METAINFO_ANNOUNCE_MAX ||
        memchr(data + value.start, 0, length))
        return -1;
    memcpy(out, data + value.start, length);
    out[length] = '\0';
    return 0;
}

static int parse_announce_list(parser *p, const uint8_t *data,
                               char out[PS5TC_METAINFO_ANNOUNCE_MAX]) {
    if (p->pos >= p->size || data[p->pos++] != 'l') return -1;
    while (p->pos < p->size && data[p->pos] != 'e') {
        if (data[p->pos] == 'l') {
            ++p->pos;
            while (p->pos < p->size && data[p->pos] != 'e') {
                span value;
                if (parse_string(p, &value) != 0) return -1;
                if (out[0] == '\0' &&
                    copy_announce_url(data, value, out) != 0)
                    return -1;
            }
            if (p->pos >= p->size || data[p->pos++] != 'e') return -1;
        } else {
            span value;
            if (parse_string(p, &value) != 0) return -1;
            if (out[0] == '\0' &&
                copy_announce_url(data, value, out) != 0)
                return -1;
        }
    }
    if (p->pos >= p->size || data[p->pos++] != 'e') return -1;
    return 0;
}

int ps5tc_metainfo_parse(const uint8_t *data, size_t size, ps5tc_metainfo *out) {
    parser p; span top, key, value; int found=0, have_announce=0;
    if(!data||!out||!size) return -1;
    memset(out,0,sizeof(*out));p.data=data;p.size=size;p.pos=0;p.depth=0;
    if(data[p.pos++]!='d') return -1;
    while(p.pos<size && data[p.pos]!='e') {
        if(parse_string(&p,&key)) return -1;
        if(key_is(data,key,"announce")) {
            if (have_announce || parse_string(&p, &value) != 0 ||
                copy_announce_url(data, value, out->announce_url) != 0)
                return -1;
            have_announce = 1;
        } else if(key_is(data,key,"announce-list")) {
            if (parse_announce_list(&p, data, out->announce_url) != 0)
                return -1;
        } else if(key_is(data,key,"info")) {
            if(found || p.pos>=size || data[p.pos]!='d') return -1;
            if(skip_value(&p,&value)) return -1;
            top=value;found=1;
        } else if(skip_value(&p,NULL)) return -1;
    }
    if(p.pos>=size || data[p.pos++]!='e' || p.pos!=size || !found) return -1;
    if(parse_info(data,top,out)) return -1;
    sha1(data+top.start,top.end-top.start,out->info_hash);
    return 0;
}

void ps5tc_sha1_digest(const uint8_t *data, size_t size, uint8_t out[20]) {
    if (!data || !out) return;
    sha1(data, size, out);
}

int ps5tc_metainfo_piece_hash(const ps5tc_metainfo *info, uint64_t piece_index, uint8_t out[20]) {
    if (!info || !out || !info->piece_hashes || piece_index >= info->piece_count) return -1;
    memcpy(out, info->piece_hashes + (size_t)piece_index * PS5TC_INFO_HASH_SIZE, PS5TC_INFO_HASH_SIZE);
    return 0;
}

void ps5tc_info_hash_hex(const uint8_t hash[20], char out[41]) {
    static const char hex[]="0123456789abcdef"; size_t i;
    if(!hash||!out)return;
    for(i=0;i<20;i++){out[i*2]=hex[hash[i]>>4];out[i*2+1]=hex[hash[i]&15];}
    out[40]='\0';
}
