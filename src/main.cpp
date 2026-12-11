#include <Arduino.h>

#include "ccnl_esp32.h"

void setup()
{
    Serial.begin(115200);
    Serial.println("[CCN-Lite] ESP32 local NDN-TLV demo");

    const ccnl_demo_result result = ccnl_esp32_run_demo();
    if (result.error != nullptr) {
        Serial.printf("[FAIL] %s\n", result.error);
        return;
    }

    Serial.printf("[CS] registered %s (Data wire bytes: %u)\n",
                  ccnl_demo_name, static_cast<unsigned>(result.data_wire_size));
    Serial.printf("[Interest] %s (wire bytes: %u)\n",
                  ccnl_demo_name, static_cast<unsigned>(result.interest_wire_size));
    Serial.printf("[Data] %s (%u payload bytes)\n",
                  result.delivered_payload, static_cast<unsigned>(result.delivered_size));
    Serial.println("[PASS] CS hit");
}

void loop()
{
    delay(1000);
}
