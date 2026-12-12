#include "espnow_transport.h"

#include <WiFi.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <atomic>
#include <cstring>

namespace espnow_transport {
namespace {

uint8_t fixed_peer[mac_size];
QueueHandle_t rx_queue;
QueueHandle_t tx_results;
std::atomic<unsigned> rx_drops{0};
size_t in_flight_length;

void on_receive(const uint8_t *mac, const uint8_t *bytes, int length)
{
    if (!mac || !bytes || length < 1 || static_cast<size_t>(length) > mtu ||
        std::memcmp(mac, fixed_peer, mac_size) != 0) {
        rx_drops.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    Frame frame{};
    frame.received_us = esp_timer_get_time();
    frame.length = static_cast<size_t>(length);
    std::memcpy(frame.source, mac, mac_size);
    std::memcpy(frame.bytes, bytes, frame.length);
    if (xQueueSend(rx_queue, &frame, 0) != pdPASS) {
        rx_drops.fetch_add(1, std::memory_order_relaxed);
    }
}

void on_send(const uint8_t *mac, esp_now_send_status_t status)
{
    if (mac && std::memcmp(mac, fixed_peer, mac_size) == 0) {
        xQueueOverwrite(tx_results, &status);
    }
}

}

esp_err_t station_address(uint8_t *address)
{
    if (!WiFi.mode(WIFI_STA)) {
        return ESP_FAIL;
    }
    return esp_wifi_get_mac(WIFI_IF_STA, address);
}

esp_err_t begin(const uint8_t *peer, uint8_t channel)
{
    WiFi.setAutoReconnect(false);
    esp_err_t error = esp_wifi_set_ps(WIFI_PS_NONE);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    if (error != ESP_OK) {
        return error;
    }
    error = esp_now_init();
    if (error != ESP_OK) {
        return error;
    }

    std::memcpy(fixed_peer, peer, mac_size);
    rx_queue = xQueueCreate(4, sizeof(Frame));
    tx_results = xQueueCreate(1, sizeof(esp_now_send_status_t));
    if (!rx_queue || !tx_results) {
        error = ESP_ERR_NO_MEM;
    } else {
        esp_now_peer_info_t peer_info{};
        std::memcpy(peer_info.peer_addr, fixed_peer, mac_size);
        peer_info.channel = channel;
        peer_info.ifidx = WIFI_IF_STA;
        error = esp_now_add_peer(&peer_info);
    }
    if (error == ESP_OK) {
        error = esp_now_register_send_cb(on_send);
    }
    if (error == ESP_OK) {
        error = esp_now_register_recv_cb(on_receive);
    }
    if (error != ESP_OK) {
        esp_now_deinit();
        if (rx_queue) {
            vQueueDelete(rx_queue);
        }
        if (tx_results) {
            vQueueDelete(tx_results);
        }
    }
    return error;
}

esp_err_t send(const uint8_t *destination, const uint8_t *bytes, size_t length)
{
    if (length == 0 || length > mtu || std::memcmp(destination, fixed_peer, mac_size) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (in_flight_length != 0) {
        return ESP_ERR_INVALID_STATE;
    }

    // ESP-IDF 4.4 allows the caller's buffer to be released after esp_now_send returns.
    const esp_err_t error = esp_now_send(destination, bytes, length);
    if (error == ESP_OK) {
        in_flight_length = length;
    }
    return error;
}

bool receive(Frame &frame)
{
    return xQueueReceive(rx_queue, &frame, 0) == pdPASS;
}

bool take_tx_result(TxResult &result)
{
    if (xQueueReceive(tx_results, &result.status, 0) != pdPASS) {
        return false;
    }
    result.length = in_flight_length;
    in_flight_length = 0;
    return true;
}

unsigned take_rx_drops()
{
    return rx_drops.exchange(0, std::memory_order_relaxed);
}

}
