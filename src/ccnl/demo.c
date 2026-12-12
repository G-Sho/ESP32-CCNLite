#include "ccnl_esp32.h"

#include <string.h>

#include "ccnl-dispatch.h"
#include "demo_packets.h"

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

struct ccnl_demo_result ccnl_esp32_run_demo(void)
{
    struct ccnl_demo_result result = {0};
    struct ccnl_prefix_s *prefix = NULL;
    struct ccnl_buf_s *data_wire = NULL;
    struct ccnl_buf_s *interest_wire = NULL;
    struct ccnl_pkt_s *parsed_data = NULL;
    struct ccnl_content_s *content = NULL;

    ccnl_core_init();
    relay.max_cache_entries = 4;
    relay.max_pit_entries = 8;
    relay.aux = &result;

    result.error = "could not create NDN name";
    prefix = ccnl_demo_prefix();
    if (!prefix) {
        goto cleanup;
    }

    result.error = "could not encode Data";
    data_wire = ccnl_demo_encode_data(prefix);
    if (!data_wire) {
        goto cleanup;
    }
    result.data_wire_size = data_wire->datalen;

    result.error = "could not parse Data";
    parsed_data = ccnl_demo_parse_data(data_wire);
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
    interest_wire = ccnl_demo_encode_interest(prefix, 1, 2000);
    if (!interest_wire) {
        goto cleanup;
    }
    result.interest_wire_size = interest_wire->datalen;

    result.error = "CS lookup did not deliver the expected Data";
    ccnl_core_RX(&relay, -1, interest_wire->data, interest_wire->datalen, NULL, 0);
    if (result.delivered_size == ccnl_demo_payload_size &&
        memcmp(result.delivered_payload, ccnl_demo_payload, ccnl_demo_payload_size) == 0) {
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
