#include "demo_packets.h"
#include "ccnl_esp32.h"
#include "ccnl-pkt-builder.h"

#include <string.h>

const char ccnl_demo_name[] = "/esp32/demo";
const uint8_t ccnl_demo_payload[] = "hello from ESP32";
const size_t ccnl_demo_payload_size = sizeof(ccnl_demo_payload) - 1;

struct ccnl_prefix_s *ccnl_demo_prefix(void)
{
    char name[sizeof(ccnl_demo_name)];
    memcpy(name, ccnl_demo_name, sizeof(name));
    return ccnl_URItoPrefix(name, CCNL_SUITE_NDNTLV, NULL);
}

struct ccnl_buf_s *ccnl_demo_encode_data(struct ccnl_prefix_s *prefix)
{
    uint8_t payload[sizeof(ccnl_demo_payload) - 1];
    memcpy(payload, ccnl_demo_payload, sizeof(payload));
    ccnl_data_opts_u options = {.ndntlv = {.finalblockid = UINT32_MAX}};
    return ccnl_mkSimpleContent(prefix, payload, sizeof(payload), NULL, &options);
}

struct ccnl_pkt_s *ccnl_demo_parse_data(struct ccnl_buf_s *wire)
{
    uint8_t *cursor = wire->data;
    size_t remaining = wire->datalen;
    uint64_t type;
    size_t length;

    if (ccnl_ndntlv_dehead(&cursor, &remaining, &type, &length) ||
        type != NDN_TLV_Data || length != remaining) {
        return NULL;
    }

    return ccnl_ndntlv_bytes2pkt(type, wire->data, &cursor, &remaining);
}

struct ccnl_buf_s *ccnl_demo_encode_interest(struct ccnl_prefix_s *prefix,
                                             uint32_t nonce, uint32_t lifetime_ms)
{
    ccnl_interest_opts_u options = {
        .ndntlv = {.nonce = nonce, .interestlifetime = lifetime_ms},
    };
    return ccnl_mkSimpleInterest(prefix, &options);
}
