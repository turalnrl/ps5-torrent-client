#include "magnet.h"
#include <string.h>

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int decode_hex(const char *s, uint8_t out[20]) {
    size_t i;
    if (strlen(s) != 40) return -1;
    for (i=0;i<20;i++) {
        int a=hexval(s[i*2]), b=hexval(s[i*2+1]);
        if (a<0 || b<0) return -1;
        out[i]=(uint8_t)((a<<4)|b);
    }
    return 0;
}
static int b32val(char c) {
    if(c>='A'&&c<='Z') c=(char)(c-'A'+'a');
    if(c>='a'&&c<='z') return c-'a';
    if(c>='2'&&c<='7') return c-'2'+26;
    return -1;
}
static int decode_base32(const char *s, uint8_t out[20]) {
    size_t i, bit=0; unsigned acc=0; unsigned bits=0;
    if(strlen(s)!=32) return -1;
    memset(out,0,20);
    for(i=0;i<32;i++) {
        int v=b32val(s[i]);
        if(v<0) return -1;
        acc=(acc<<5)|(unsigned)v; bits+=5;
        if(bits>=8) {
            bits-=8;
            if(bit>=20) return -1;
            out[bit++]=(uint8_t)(acc>>bits);
            acc &= (1U<<bits)-1U;
        }
    }
    return bit==20 && bits==0 ? 0 : -1;
}
static int hex_digit(char c) { return hexval(c)>=0; }
static int decode_dn(const char *s, char *out, size_t cap) {
    size_t n=0;
    if(!out || cap==0) return 0;
    while(*s && *s!='&') {
        unsigned char ch=(unsigned char)*s++;
        if(ch=='%') {
            int a,b;
            if(!s[0]||!s[1]) return -1;
            a=hexval(s[0]);b=hexval(s[1]);
            if(a<0||b<0)return -1;
            ch=(unsigned char)((a<<4)|b);s+=2;
        } else if(ch=='+') ch=' ';
        if(ch==0) return -1;
        if(n+1>=cap) return -1;
        out[n++]=(char)ch;
    }
    out[n]='\0'; return 0;
}
int ps5tc_magnet_parse(const char *uri, uint8_t info_hash[20],
                       char *display_name, size_t display_name_capacity) {
    const char *q, *end; int found=0;
    if(!uri||!info_hash || strncmp(uri,"magnet:?",8)!=0) return -1;
    if(display_name && display_name_capacity) display_name[0]='\0';
    q=uri+8;
    while(*q) {
        end=strchr(q,'&'); if(!end) end=q+strlen(q);
        if((size_t)(end-q)>3 && memcmp(q,"xt=",3)==0) {
            const char *v=q+3; size_t n=(size_t)(end-v);
            static const char prefix[]="urn:btih:";
            if(n>sizeof(prefix)-1 && memcmp(v,prefix,sizeof(prefix)-1)==0) {
                char hash[41]; size_t hn=n-(sizeof(prefix)-1);
                if(hn>=sizeof(hash)) return -1;
                memcpy(hash,v+sizeof(prefix)-1,hn);hash[hn]='\0';
                if(hn==40 ? decode_hex(hash,info_hash)!=0 : decode_base32(hash,info_hash)!=0) return -1;
                found=1;
            }
        } else if((size_t)(end-q)>3 && memcmp(q,"dn=",3)==0 && display_name && display_name_capacity) {
            char encoded[PS5TC_MAGNET_NAME_MAX*3+1]; size_t n=(size_t)(end-(q+3));
            if(n>=sizeof(encoded)) return -1;
            memcpy(encoded,q+3,n);encoded[n]='\0';
            if(decode_dn(encoded,display_name,display_name_capacity)!=0) return -1;
        }
        q=*end ? end+1 : end;
    }
    return found ? 0 : -1;
}
void ps5tc_info_hash_hex(const uint8_t hash[20], char out[41]) {
    static const char h[]="0123456789abcdef"; size_t i;
    if(!hash||!out)return;
    for(i=0;i<20;i++){out[i*2]=h[hash[i]>>4];out[i*2+1]=h[hash[i]&15];}
    out[40]='\0';
}
