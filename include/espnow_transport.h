#pragma once

#include <esp_now.h>

namespace espnow_transport {

constexpr size_t mac_size = ESP_NOW_ETH_ALEN;
constexpr size_t mtu = ESP_NOW_MAX_DATA_LEN;

struct Frame {
    uint8_t source[mac_size];
    uint8_t bytes[mtu];
    size_t length;
    int64_t received_us;
};

struct TxResult {
    size_t length;
    esp_now_send_status_t status;
};

esp_err_t station_address(uint8_t *address);
esp_err_t begin(const uint8_t *peer, uint8_t channel);
esp_err_t send(const uint8_t *destination, const uint8_t *bytes, size_t length);
bool receive(Frame &frame);
bool take_tx_result(TxResult &result);
unsigned take_rx_drops();

}
