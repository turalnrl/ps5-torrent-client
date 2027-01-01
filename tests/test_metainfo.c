#include "metainfo.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    /* info = d6:lengthi1e4:name1:x12:piece lengthi1e6:pieces20:<20 zero bytes>e */
    static const unsigned char torrent[] = {
        'd','4',':','i','n','f','o','d',
        '6',':','l','e','n','g','t','h','i','1','e',
        '4',':','n','a','m','e','1',':','x',
        '1','2',':','p','i','e','c','e',' ','l','e','n','g','t','h','i','1','e',
        '6',':','p','i','e','c','e','s','2','0',':',
        0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
        'e','e'
    };
    ps5tc_metainfo m; char hex[41];
    assert(ps5tc_metainfo_parse(torrent,sizeof(torrent),&m)==0);
    assert(strcmp(m.name,"x")==0);
    assert(m.total_length==1 && m.piece_length==1 && m.piece_count==1);
    { unsigned char piece_hash[20];
      assert(ps5tc_metainfo_piece_hash(&m,0,piece_hash)==0);
      assert(piece_hash[0]==0 && piece_hash[19]==0);
      assert(ps5tc_metainfo_piece_hash(&m,1,piece_hash)!=0);
    }
    { unsigned char digest[20]; char digest_hex[41];
      static const unsigned char abc[]={'a','b','c'};
      ps5tc_sha1_digest(abc,sizeof(abc),digest);
      ps5tc_info_hash_hex(digest,digest_hex);
      assert(strcmp(digest_hex,"a9993e364706816aba3e25717850c26c9cd0d89d")==0);
    }
    ps5tc_info_hash_hex(m.info_hash,hex);
    assert(strcmp(hex,"29a1a44920a1e2be8c20f57309ec614f176e814f")==0);
    assert(ps5tc_metainfo_parse(torrent,sizeof(torrent)-1,&m)!=0);
    {
        static const char traversal[] =
            "d4:infod6:lengthi1e4:name2:..12:piece lengthi1e6:pieces20:aaaaaaaaaaaaaaaaaaaaee";
        static const char mismatch[] =
            "d4:infod6:lengthi2e4:name1:x12:piece lengthi1e6:pieces20:aaaaaaaaaaaaaaaaaaaaee";
        assert(ps5tc_metainfo_parse((const uint8_t *)traversal,sizeof(traversal)-1,&m)!=0);
        assert(ps5tc_metainfo_parse((const uint8_t *)mismatch,sizeof(mismatch)-1,&m)!=0);
    }
    {
        static const char empty_file[] =
            "d4:infod6:lengthi0e4:name1:x12:piece lengthi1e6:pieces0:ee";
        assert(ps5tc_metainfo_parse((const uint8_t *)empty_file,
                                    sizeof(empty_file)-1,&m)==0);
        assert(m.total_length==0 && m.piece_count==0);
    }
    puts("metainfo parser tests passed");
    return 0;
}
