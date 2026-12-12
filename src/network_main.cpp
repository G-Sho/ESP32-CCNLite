#include <Arduino.h>
#include <esp_system.h>
#include <esp_timer.h>

#include <cctype>
#include <cstdlib>
#include <cstring>

#include "ccnl_esp32.h"
#include "ccnl_espnow_relay.h"
#include "espnow_config.h"
#include "espnow_transport.h"

namespace {

#ifdef CCNL_PRODUCER
constexpr bool is_producer = true;
#else
constexpr bool is_producer = false;
#endif
constexpr const char *role = is_producer ? "Producer" : "Consumer";
constexpr const char *outgoing_type = is_producer ? "Data" : "Interest";
constexpr const char *incoming_type = is_producer ? "Interest" : "Data";
constexpr int64_t ageing_interval_us = 1000000;
bool ready;
int64_t interest_start_us;
int64_t next_ageing_us;

bool parse_mac(const char *text, uint8_t *mac)
{
    if (std::strlen(text) != espnow_transport::mac_size * 3 - 1) {
        return false;
    }

    uint8_t any_bit = 0;
    for (size_t i = 0; i < espnow_transport::mac_size; ++i) {
        const char *pair = text + i * 3;
        if (!std::isxdigit(static_cast<unsigned char>(pair[0])) ||
            !std::isxdigit(static_cast<unsigned char>(pair[1])) ||
            (i + 1 < espnow_transport::mac_size && pair[2] != ':')) {
            return false;
        }
        const char hex[] = {pair[0], pair[1], '\0'};
        mac[i] = static_cast<uint8_t>(std::strtoul(hex, nullptr, 16));
        any_bit |= mac[i];
    }
    return any_bit != 0 && (mac[0] & 1) == 0;
}

void log_station_mac(const uint8_t *mac)
{
    Serial.printf("[MAC] STA %02X:%02X:%02X:%02X:%02X:%02X\n",
                  mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

void send_frame(const uint8_t *mac, const uint8_t *bytes, size_t length)
{
    const esp_err_t error = espnow_transport::send(mac, bytes, length);
    Serial.printf("[TX request] %s bytes=%u status=%s\n",
                  outgoing_type, static_cast<unsigned>(length), esp_err_to_name(error));
}

void process_frame(espnow_transport::Frame &frame)
{
    const int before = ccnl_espnow_relay_pit_count();
    if (!is_producer && before != 0 && frame.received_us < interest_start_us) {
        Serial.println("[RX drop] Data arrived before the current Interest");
        return;
    }
    const auto result = ccnl_espnow_relay_rx(frame.source, frame.bytes, frame.length);
    const int after = ccnl_espnow_relay_pit_count();
    Serial.printf("[RX] %s bytes=%u status=%s\n", incoming_type,
                  static_cast<unsigned>(frame.length), result.accepted ? "dispatched" : "rejected");
    if (!is_producer && result.accepted) {
        Serial.printf("[PIT] Data %d -> %d\n", before, after);
        if (!result.delivered) {
            Serial.println("[RX] Data did not satisfy a local Interest");
        } else if (result.payload_matches && before == 1 && after == 0) {
            Serial.printf("[PASS] Data payload verified, bytes=%u rtt_us=%lld\n",
                          static_cast<unsigned>(result.payload_size),
                          static_cast<long long>(frame.received_us - interest_start_us));
        } else {
            Serial.println("[FAIL] Data payload or PIT state did not match");
        }
    }
}

void process_radio()
{
    espnow_transport::TxResult tx{};
    if (espnow_transport::take_tx_result(tx)) {
        Serial.printf("[TX result] %s bytes=%u link=%s\n", outgoing_type,
                      static_cast<unsigned>(tx.length),
                      tx.status == ESP_NOW_SEND_SUCCESS ? "success" : "failure");
    }

    espnow_transport::Frame frame{};
    if (espnow_transport::receive(frame)) {
        process_frame(frame);
    }

    const unsigned drops = espnow_transport::take_rx_drops();
    if (drops != 0) {
        Serial.printf("[RX drop] invalid frame, unexpected peer, or full queue, count=%u\n", drops);
    }
}

void send_interest()
{
    const int before = ccnl_espnow_relay_pit_count();
    if (before != 0) {
        Serial.println("[Interest] already pending");
        return;
    }
    interest_start_us = esp_timer_get_time();
    const size_t length = ccnl_espnow_relay_interest(esp_random());
    const int after = ccnl_espnow_relay_pit_count();
    Serial.printf("[Interest] %s bytes=%u\n", ccnl_demo_name, static_cast<unsigned>(length));
    Serial.printf("[PIT] Interest %d -> %d\n", before, after);
    if (length == 0 || after != 1) {
        Serial.println("[FAIL] Interest did not create a PIT entry");
    }
}

}

void setup()
{
    Serial.begin(115200);
    Serial.printf("[CCN-Lite] ESP-NOW %s\n", role);

    uint8_t local[espnow_transport::mac_size];
    const esp_err_t station_error = espnow_transport::station_address(local);
    if (station_error != ESP_OK) {
        Serial.printf("[FAIL] Wi-Fi STA: %s\n", esp_err_to_name(station_error));
        return;
    }
    log_station_mac(local);

    uint8_t peer[espnow_transport::mac_size];
    const char *peer_text = is_producer ? espnow_config::consumer_mac : espnow_config::producer_mac;
    if (!parse_mac(peer_text, peer) || std::memcmp(local, peer, sizeof(peer)) == 0) {
        Serial.println("[CONFIG] Set the other device's STA MAC in include/espnow_config.local.h");
        return;
    }
    static_assert(espnow_config::channel >= 1 && espnow_config::channel <= 13, "Wi-Fi channel");
    const char *relay_error = ccnl_espnow_relay_init(
        is_producer, peer, espnow_transport::mtu, send_frame);
    if (relay_error) {
        Serial.printf("[FAIL] %s\n", relay_error);
        return;
    }
    const esp_err_t radio_error = espnow_transport::begin(peer, espnow_config::channel);
    if (radio_error != ESP_OK) {
        Serial.printf("[FAIL] ESP-NOW init: %s\n", esp_err_to_name(radio_error));
        return;
    }

    Serial.printf("[ESP-NOW] peer=%s channel=%u mtu=%u\n", peer_text, espnow_config::channel,
                  static_cast<unsigned>(espnow_transport::mtu));
    if (is_producer) {
        Serial.printf("[CS] registered %s\n", ccnl_demo_name);
    } else {
        Serial.printf("[FIB] %s -> %s\n", ccnl_demo_name, peer_text);
        Serial.println("[Ready] Send i to issue one Interest");
    }
    next_ageing_us = esp_timer_get_time() + ageing_interval_us;
    ready = true;
}

void loop()
{
    if (ready) {
        process_radio();
        const int64_t now = esp_timer_get_time();
        if (now >= next_ageing_us) {
            const int before = ccnl_espnow_relay_pit_count();
            ccnl_espnow_relay_age();
            const int after = ccnl_espnow_relay_pit_count();
            if (before != 0 && after == 0) {
                Serial.printf("[PIT] expiry %d -> %d\n", before, after);
                Serial.println("[FAIL] Interest timed out");
            }
            next_ageing_us = now + ageing_interval_us;
        }
        if (!is_producer && Serial.available() > 0 && Serial.read() == 'i') {
            send_interest();
        }
    }
    delay(1);
}
