#ifndef CCNL_ESP32_LINKLAYER_H
#define CCNL_ESP32_LINKLAYER_H

#include <stddef.h>
#include <stdint.h>
#include <sys/socket.h>

#ifndef AF_PACKET
#define AF_PACKET 17
#endif

// CCN-Lite uses this address in memory. Match the ESP-IDF lwIP sockaddr prefix.
struct sockaddr_ll {
    uint8_t sll_len;
    sa_family_t sll_family;
    uint16_t sll_protocol;
    uint8_t sll_halen;
    uint8_t sll_addr[8];
};

_Static_assert(offsetof(struct sockaddr_ll, sll_family) ==
               offsetof(struct sockaddr, sa_family), "socket address family offset");

#endif
