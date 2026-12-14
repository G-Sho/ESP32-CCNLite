#include "ccnl-dispatch.h"
#include "demo_packets.h"
#include <string.h>

extern void sample_memory(const char *, const char *, int, int, int);

enum table { FIB, PIT, CS };
static const char *const labels[] = {"FIB", "PIT", "CS"};
static struct ccnl_relay_s relay;
static struct ccnl_face_s *face;

int ccnl_app_RX(struct ccnl_relay_s *r, struct ccnl_content_s *data)
{
    return -1; // No local delivery in this experiment.
}

static struct ccnl_pkt_s *parse_interest(struct ccnl_buf_s *wire)
{
    uint8_t *cursor = wire->data;
    size_t remaining = wire->datalen, length;
    uint64_t type;
    if (ccnl_ndntlv_dehead(&cursor, &remaining, &type, &length) ||
        type != NDN_TLV_Interest || length != remaining)
        return NULL;
    return ccnl_ndntlv_bytes2pkt(type, wire->data, &cursor, &remaining);
}

static int insert_entry(enum table table, int id)
{
    char name[] = "/esp32/m000";
    name[9] += id / 10;
    name[10] += id % 10;
    struct ccnl_prefix_s *prefix = ccnl_URItoPrefix(name, CCNL_SUITE_NDNTLV, NULL);
    if (!prefix)
        return 0;
    if (table == FIB) {
        if (!ccnl_fib_add_entry(&relay, prefix, face))
            return 1;
        ccnl_prefix_free(prefix);
        return 0;
    }

    struct ccnl_buf_s *wire = table == PIT ?
        ccnl_demo_encode_interest(prefix, id, 2000) : ccnl_demo_encode_data(prefix);
    ccnl_prefix_free(prefix);
    if (!wire)
        return 0;
    struct ccnl_pkt_s *pkt = table == PIT ?
        parse_interest(wire) : ccnl_demo_parse_data(wire);
    ccnl_free(wire);
    if (!pkt)
        return 0;

    if (table == PIT) {
        struct ccnl_interest_s *interest = ccnl_interest_new(&relay, face, &pkt);
        if (!interest) {
            ccnl_pkt_free(pkt);
            return 0;
        }
        if (ccnl_interest_append_pending(interest, face)) {
            ccnl_interest_remove(&relay, interest);
            return 0;
        }
        return 1;
    }
    if (pkt->contlen != 16 || !pkt->content ||
        memcmp(pkt->content, ccnl_demo_payload, 16)) {
        ccnl_pkt_free(pkt);
        return 0;
    }
    struct ccnl_content_s *content = ccnl_content_new(&pkt);
    if (!content || ccnl_cs_add(&relay, content)) {
        ccnl_pkt_free(pkt);
        ccnl_content_free(content);
        return 0;
    }
    return 1;
}

static int count_entries(enum table table)
{
    int count = 0;
    if (table == FIB) {
        for (struct ccnl_forward_s *f = relay.fib; f; f = f->next)
            count++;
    } else if (table == PIT) {
        for (struct ccnl_interest_s *i = relay.pit; i; i = i->next)
            count++;
    } else {
        for (struct ccnl_content_s *c = relay.contents; c; c = c->next)
            count++;
    }
    return count;
}

static int measure(enum table table)
{
    const int limit = table == FIB ? 16 : 8;
    int actual = count_entries(table);
    sample_memory(labels[table], "fill", 0, actual, actual == 0);
    for (int target = 1; target <= limit; target *= 2) {
        int ok = 1;
        while (actual < target) {
            if (!insert_entry(table, actual + 1)) {
                ok = 0;
                break;
            }
            actual++;
        }
        actual = count_entries(table);
        sample_memory(labels[table], "fill", target, actual, ok && actual == target);
        if (!ok || actual != target)
            break;
    }
    while (relay.fib)
        if (ccnl_fib_rem_entry(&relay, NULL, NULL))
            break;
    while (relay.pit)
        ccnl_interest_remove(&relay, relay.pit);
    while (relay.contents)
        ccnl_content_remove(&relay, relay.contents);
    actual = count_entries(table);
    sample_memory(labels[table], "clear", 0, actual, actual == 0);
    return actual == 0;
}

void run_memory(void)
{
    ccnl_core_init();
    relay.max_cache_entries = 8;
    relay.max_pit_entries = 8;
    face = ccnl_get_face_or_create(&relay, -1, NULL, 0);
    sample_memory("ALL", "init", 0, 0, face != NULL);
    if (face && measure(FIB) && measure(PIT))
        measure(CS);
    ccnl_core_cleanup(&relay);
}
