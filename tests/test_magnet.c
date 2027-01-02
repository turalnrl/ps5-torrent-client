#include "magnet.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    uint8_t h[20]; char hex[41], name[256];
    assert(ps5tc_magnet_parse("magnet:?xt=urn:btih:29a1a44920a1e2be8c20f57309ec614f176e814f&dn=My%20Torrent",h,name,sizeof(name))==0);
    ps5tc_info_hash_hex(h,hex);
    assert(strcmp(hex,"29a1a44920a1e2be8c20f57309ec614f176e814f")==0);
    assert(strcmp(name,"My Torrent")==0);
    assert(ps5tc_magnet_parse("magnet:?dn=Name&xt=urn:btih:FGQ2ISJAUHRL5DBA6VZQT3DBJ4LW5AKP",h,name,sizeof(name))==0);
    ps5tc_info_hash_hex(h,hex);
    assert(strcmp(hex,"29a1a44920a1e2be8c20f57309ec614f176e814f")==0);
    assert(ps5tc_magnet_parse("magnet:?xt=urn:btih:bad",h,name,sizeof(name))!=0);
    assert(ps5tc_magnet_parse(
        "magnet:?xt=urn:btih:29a1a44920a1e2be8c20f57309ec614f176e814f&xt=urn:btih:29a1a44920a1e2be8c20f57309ec614f176e814f",
        h,name,sizeof(name))!=0);
    assert(ps5tc_magnet_parse(
        "magnet:?xt=urn:btih:29a1a44920a1e2be8c20f57309ec614f176e814f&dn=../unsafe",
        h,name,sizeof(name))!=0);
    assert(ps5tc_magnet_parse(
        "magnet:?xt=urn:btih:29a1a44920a1e2be8c20f57309ec614f176e814f&dn=bad%00name",
        h,name,sizeof(name))!=0);
    puts("magnet parser tests passed"); return 0;
}
