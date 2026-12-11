#include "ccnl_esp32.h"

#include <string.h>

#include "ccnl-core.h"
#include "ccnl-dispatch.h"
#include "ccnl-pkt-builder.h"

const char ccnl_demo_name[] = "/esp32/demo";
static const char demo_payload[] = "hello from ESP32";
static struct ccnl_relay_s relay;

int ccnl_app_RX(struct ccnl_relay_s *active_relay, struct ccnl_content_s *data)
{
    struct ccnl_demo_result *result = active_relay->aux;
    if (!result || !data || !data->pkt || !data->pkt->content ||
        data->pkt->contlen >= sizeof(result->delivered_payload)) {
        return -1;
    }

    result->delivered_size = data->pkt->contlen;
    memcpy(result->delivered_payload, data->pkt->content, result->delivered_size);
    result->delivered_payload[result->delivered_size] = '\0';
    return 0;
}

static struct ccnl_pkt_s *parse_data(struct ccnl_buf_s *wire)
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

struct ccnl_demo_result ccnl_esp32_run_demo(void)
{
    struct ccnl_demo_result result = {0};
    char name[sizeof(ccnl_demo_name)];
    uint8_t payload[sizeof(demo_payload) - 1];
    struct ccnl_prefix_s *prefix = NULL;
    struct ccnl_buf_s *data_wire = NULL;
    struct ccnl_buf_s *interest_wire = NULL;
    struct ccnl_pkt_s *parsed_data = NULL;
    struct ccnl_content_s *content = NULL;
    ccnl_data_opts_u data_options = {.ndntlv = {.finalblockid = UINT32_MAX}};
    ccnl_interest_opts_u interest_options = {
        .ndntlv = {.nonce = 1, .interestlifetime = 2000},
    };

    memcpy(name, ccnl_demo_name, sizeof(name));
    memcpy(payload, demo_payload, sizeof(payload));
    ccnl_core_init();
    relay.max_cache_entries = 4;
    relay.max_pit_entries = 8;
    relay.aux = &result;

    result.error = "could not create NDN name";
    prefix = ccnl_URItoPrefix(name, CCNL_SUITE_NDNTLV, NULL);
    if (!prefix) {
        goto cleanup;
    }

    result.error = "could not encode Data";
    data_wire = ccnl_mkSimpleContent(prefix, payload, sizeof(payload), NULL, &data_options);
    if (!data_wire) {
        goto cleanup;
    }
    result.data_wire_size = data_wire->datalen;

    result.error = "could not parse Data";
    parsed_data = parse_data(data_wire);
    if (!parsed_data) {
        goto cleanup;
    }

    result.error = "could not add Data to the CS";
    content = ccnl_content_new(&parsed_data);
    if (!content || ccnl_cs_add(&relay, content) != 0) {
        goto cleanup;
    }
    content = NULL; // The relay owns the cached Data.

    result.error = "could not encode Interest";
    interest_wire = ccnl_mkSimpleInterest(prefix, &interest_options);
    if (!interest_wire) {
        goto cleanup;
    }
    result.interest_wire_size = interest_wire->datalen;

    result.error = "CS lookup did not deliver the expected Data";
    ccnl_core_RX(&relay, -1, interest_wire->data, interest_wire->datalen, NULL, 0);
    if (result.delivered_size == sizeof(payload) &&
        memcmp(result.delivered_payload, payload, sizeof(payload)) == 0) {
        result.error = NULL;
    }

cleanup:
    ccnl_free(interest_wire);
    ccnl_free(data_wire);
    if (prefix) {
        ccnl_prefix_free(prefix);
    }
    ccnl_pkt_free(parsed_data);
    ccnl_content_free(content);
    ccnl_core_cleanup(&relay);
    relay.aux = NULL;
    return result;
}
