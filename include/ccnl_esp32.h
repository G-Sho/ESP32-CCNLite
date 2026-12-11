#ifndef CCNL_ESP32_H
#define CCNL_ESP32_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct ccnl_demo_result {
    size_t data_wire_size;
    size_t interest_wire_size;
    size_t delivered_size;
    char delivered_payload[32];
    const char *error;
};

extern const char ccnl_demo_name[];
struct ccnl_demo_result ccnl_esp32_run_demo(void);

#ifdef __cplusplus
}
#endif

#endif
