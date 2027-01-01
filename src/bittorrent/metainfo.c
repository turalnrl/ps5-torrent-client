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
    if (!n || n > PS5TC_METAINFO_NAME_MAX || memchr(d + s.start, 0, n)) return -1;
    /* The name becomes a file or directory name: reject path traversal. */
    if (memchr(d + s.start, '/', n) || memchr(d + s.start, '\\\\', n) ||
        (d[s.start] == '.' && (n == 1 || (n == 2 && d[s.start + 1] == '.')))) return -1;
    memcpy(out, d + s.start, n);
    out[n] = '\0';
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
            while(q.pos<list.end && d[q.pos]!='e') {
                span file; int found=0; parser fp;
                if(skip_value(&q,&file)!=0 || d[file.start]!='d') return -1;
                fp.data=d; fp.size=file.end; fp.pos=file.start+1; fp.depth=0;
                while(fp.pos<file.end && d[fp.pos]!='e') {
                    span fk; int64_t fv;
                    if(parse_string(&fp,&fk)!=0) return -1;
                    if(key_is(d,fk,"length")) {
                        if(parse_integer(&fp,&fv)!=0 || fv<0 ||
                           UINT64_MAX-out->total_length<(uint64_t)fv) return -1;
                        out->total_length+=(uint64_t)fv; found=1;
                    } else if(skip_value(&fp,NULL)!=0) return -1;
                }
                if(!found || fp.pos>=file.end || d[fp.pos++]!='e') return -1;
            }
            if(q.pos>=list.end || d[q.pos++]!='e') return -1;
            have_size=1;
        } else if(skip_value(&p,NULL)!=0) return -1;
    }
    if(p.pos>=info.end || d[p.pos++]!='e') return -1;
    if(!have_name || !have_piece || !have_pieces || !have_size) return -1;
    /* The number of piece hashes must match the content size. */
    if(out->piece_count != out->total_length/out->piece_length +
                           (out->total_length%out->piece_length!=0)) return -1;
    return 0;
}

int ps5tc_metainfo_parse(const uint8_t *data, size_t size, ps5tc_metainfo *out) {
    parser p; span top, key, value; int found=0;
    if(!data||!out||!size) return -1;
    memset(out,0,sizeof(*out));p.data=data;p.size=size;p.pos=0;p.depth=0;
    if(data[p.pos++]!='d') return -1;
    while(p.pos<size && data[p.pos]!='e') {
        if(parse_string(&p,&key)) return -1;
        if(key_is(data,key,"info")) {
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
