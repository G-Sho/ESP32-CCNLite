#include "ccnl_espnow_relay.h"

#include <string.h>

#include "ccnl-dispatch.h"
#include "demo_packets.h"

enum { MAC_SIZE = 6, ESPNOW_IF = 0, INTEREST_LIFETIME_MS = 3000 };
static struct ccnl_relay_s relay;
static ccnl_espnow_tx transmit;
static bool is_producer;
static sockunion peer_address;

static void link_tx(struct ccnl_relay_s *active_relay, struct ccnl_if_s *interface,
                    sockunion *destination, struct ccnl_buf_s *buffer)
{
    (void)active_relay;
    (void)interface;
    if (destination->sa.sa_family == AF_PACKET && destination->linklayer.sll_halen == MAC_SIZE) {
        transmit(destination->linklayer.sll_addr, buffer->data, buffer->datalen);
    }
}

int ccnl_app_RX(struct ccnl_relay_s *active_relay, struct ccnl_content_s *data)
{
    struct ccnl_espnow_rx_result *result = active_relay->aux;
    if (!result || !data->pkt || !data->pkt->content) {
        return -1;
    }

    result->delivered = true;
    result->payload_size = data->pkt->contlen;
    result->payload_matches = result->payload_size == ccnl_demo_payload_size &&
        memcmp(data->pkt->content, ccnl_demo_payload, ccnl_demo_payload_size) == 0;
    return 0;
}

static bool register_producer_data(struct ccnl_prefix_s *prefix, size_t mtu)
{
    struct ccnl_buf_s *wire = ccnl_demo_encode_data(prefix);
    if (!wire) {
        return false;
    }
    struct ccnl_pkt_s *packet = wire->datalen <= mtu ? ccnl_demo_parse_data(wire) : NULL;
    ccnl_free(wire);
    if (!packet) {
        return false;
    }
    struct ccnl_content_s *content = ccnl_content_new(&packet);
    if (!content) {
        ccnl_pkt_free(packet);
        return false;
    }
    content->flags |= CCNL_CONTENT_FLAGS_STATIC;
    if (ccnl_cs_add(&relay, content) == 0) {
        return true;
    }
    ccnl_content_free(content);
    return false;
}

const char *ccnl_espnow_relay_init(bool producer, const uint8_t *peer, size_t mtu,
                                  ccnl_espnow_tx send)
{
    ccnl_core_init();
    is_producer = producer;
    transmit = send;
    relay.ccnl_ll_TX_ptr = link_tx;
    relay.max_cache_entries = producer ? 1 : 0;
    relay.max_pit_entries = 1;
    relay.ifcount = 1;
    relay.ifs[ESPNOW_IF].sock = -1;
    relay.ifs[ESPNOW_IF].mtu = (int)mtu;
    relay.ifs[ESPNOW_IF].addr.sa.sa_family = AF_PACKET;

    peer_address.linklayer.sll_len = sizeof(peer_address.linklayer);
    peer_address.linklayer.sll_family = AF_PACKET;
    peer_address.linklayer.sll_halen = MAC_SIZE;
    memcpy(peer_address.linklayer.sll_addr, peer, MAC_SIZE);
    struct ccnl_face_s *face = ccnl_get_face_or_create(
        &relay, ESPNOW_IF, &peer_address.sa, sizeof(peer_address.linklayer));
    if (!face) {
        return "could not create peer face";
    }
    face->flags |= CCNL_FACE_FLAGS_STATIC;

    struct ccnl_prefix_s *prefix = ccnl_demo_prefix();
    if (!prefix) {
        ccnl_face_remove(&relay, face);
        return "could not create demo name";
    }
    if (!producer && ccnl_fib_add_entry(&relay, prefix, face) == 0) {
        return NULL; // The FIB owns the prefix.
    }
    const bool registered = producer && register_producer_data(prefix, mtu);
    ccnl_prefix_free(prefix);
    if (registered) {
        return NULL;
    }

    ccnl_face_remove(&relay, face);
    return producer ? "could not register Data in the CS" : "could not register static FIB";
}

size_t ccnl_espnow_relay_interest(uint32_t nonce)
{
    struct ccnl_prefix_s *prefix = ccnl_demo_prefix();
    if (!prefix) {
        return 0;
    }
    struct ccnl_buf_s *wire = ccnl_demo_encode_interest(prefix, nonce, INTEREST_LIFETIME_MS);
    ccnl_prefix_free(prefix);
    if (!wire) {
        return 0;
    }
    const size_t length = wire->datalen;
    ccnl_core_RX(&relay, -1, wire->data, length, NULL, 0);
    ccnl_free(wire);
    return length;
}

struct ccnl_espnow_rx_result ccnl_espnow_relay_rx(const uint8_t *mac, uint8_t *packet,
                                                size_t length)
{
    struct ccnl_espnow_rx_result result = {0};
    uint8_t *cursor = packet;
    size_t remaining = length;
    size_t tlv_length;
    uint64_t type;
    if (memcmp(mac, peer_address.linklayer.sll_addr, MAC_SIZE) != 0 ||
        length == 0 || length > (size_t)relay.ifs[ESPNOW_IF].mtu ||
        ccnl_ndntlv_dehead(&cursor, &remaining, &type, &tlv_length) != 0 ||
        tlv_length != remaining || (is_producer ? type != NDN_TLV_Interest : type != NDN_TLV_Data)) {
        return result;
    }

    result.accepted = true;
    relay.aux = &result;
    ccnl_core_RX(&relay, ESPNOW_IF, packet, length, &peer_address.sa, sizeof(peer_address.linklayer));
    relay.aux = NULL;
    return result;
}

int ccnl_espnow_relay_pit_count(void)
{
    return relay.pitcnt;
}

void ccnl_espnow_relay_age(void)
{
    ccnl_do_ageing(&relay, NULL);
}
