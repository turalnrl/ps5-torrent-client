#include "peer_session.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static void set_u32(uint8_t *p, uint32_t v) {
    p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16);
    p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v;
}

int main(void) {
    ps5tc_peer_session s;
    ps5tc_peer_event e;
    uint8_t bitmap[2], payload[16];
    ps5tc_peer_message_view m;

    assert(ps5tc_peer_session_init(&s, 10, bitmap, sizeof(bitmap)) == 0);
    assert(s.peer_choking && !s.peer_interested);
    assert(ps5tc_peer_session_has_piece(&s, 0) == 0);

    m.keep_alive=0; m.id=PS5TC_PEER_UNCHOKE; m.payload=NULL; m.payload_size=0;
    assert(ps5tc_peer_session_apply(&s,&m,&e)==0);
    assert(!s.peer_choking && e.type==PS5TC_PEER_EVENT_STATE_CHANGED);

    m.id=PS5TC_PEER_HAVE; m.payload=payload; m.payload_size=4;
    set_u32(payload, 9);
    assert(ps5tc_peer_session_apply(&s,&m,&e)==0);
    assert(e.type==PS5TC_PEER_EVENT_HAVE && e.piece_index==9);
    assert(ps5tc_peer_session_has_piece(&s,9));

    m.id=PS5TC_PEER_BITFIELD; m.payload=payload; m.payload_size=2;
    payload[0]=0x80; payload[1]=0x40; /* pieces 0 and 9 */
    assert(ps5tc_peer_session_apply(&s,&m,&e)==0);
    assert(ps5tc_peer_session_has_piece(&s,0));
    assert(ps5tc_peer_session_has_piece(&s,9));
    assert(ps5tc_peer_session_apply(&s,&m,&e)==-1); /* only one bitfield */

    m.id=PS5TC_PEER_REQUEST; m.payload_size=12;
    set_u32(payload,3); set_u32(payload+4,16384); set_u32(payload+8,8192);
    assert(ps5tc_peer_session_apply(&s,&m,&e)==0);
    assert(e.type==PS5TC_PEER_EVENT_REQUEST && e.begin==16384 && e.block_length==8192);

    m.id=PS5TC_PEER_PIECE; m.payload_size=11;
    set_u32(payload,3); set_u32(payload+4,0); payload[8]=1; payload[9]=2; payload[10]=3;
    assert(ps5tc_peer_session_apply(&s,&m,&e)==0);
    assert(e.type==PS5TC_PEER_EVENT_PIECE && e.block_length==3 && e.block_data[2]==3);

    payload[0] = 3; payload[1] = 'x'; payload[2] = 'y';
    m.id = PS5TC_PEER_EXTENDED; m.payload = payload; m.payload_size = 3;
    assert(ps5tc_peer_session_apply(&s, &m, &e) == 0);
    assert(e.type == PS5TC_PEER_EVENT_EXTENDED && e.extension_id == 3);
    assert(e.extension_payload_size == 2 && memcmp(e.extension_payload, "xy", 2) == 0);
    m.payload_size = 0;
    assert(ps5tc_peer_session_apply(&s, &m, &e) == -1);

    set_u32(payload,10);
    m.id=PS5TC_PEER_HAVE; m.payload_size=4;
    assert(ps5tc_peer_session_apply(&s,&m,&e)==-1);
    assert(ps5tc_peer_session_set_local_interest(&s,1)==0 && s.local_interested);
    assert(ps5tc_peer_session_set_local_choking(&s,0)==0 && !s.local_choking);
    assert(ps5tc_peer_session_init(&s,10,bitmap,0)==-1);
    return 0;
}
