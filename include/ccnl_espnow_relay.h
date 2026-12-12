#ifndef CCNL_ESPNOW_RELAY_H
#define CCNL_ESPNOW_RELAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*ccnl_espnow_tx)(const uint8_t *mac, const uint8_t *packet, size_t length);

struct ccnl_espnow_rx_result {
    bool accepted;
    bool delivered;
    bool payload_matches;
    size_t payload_size;
};

const char *ccnl_espnow_relay_init(bool producer, const uint8_t *peer, size_t mtu,
                                  ccnl_espnow_tx send);
size_t ccnl_espnow_relay_interest(uint32_t nonce);
struct ccnl_espnow_rx_result ccnl_espnow_relay_rx(const uint8_t *mac, uint8_t *packet,
                                                size_t length);
int ccnl_espnow_relay_pit_count(void);
void ccnl_espnow_relay_age(void);

#ifdef __cplusplus
}
#endif

#endif
