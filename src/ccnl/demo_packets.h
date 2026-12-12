#ifndef CCNL_DEMO_PACKETS_H
#define CCNL_DEMO_PACKETS_H

#include "ccnl-core.h"

extern const uint8_t ccnl_demo_payload[];
extern const size_t ccnl_demo_payload_size;

struct ccnl_prefix_s *ccnl_demo_prefix(void);
struct ccnl_buf_s *ccnl_demo_encode_data(struct ccnl_prefix_s *prefix);
struct ccnl_pkt_s *ccnl_demo_parse_data(struct ccnl_buf_s *wire);
struct ccnl_buf_s *ccnl_demo_encode_interest(struct ccnl_prefix_s *prefix,
                                             uint32_t nonce, uint32_t lifetime_ms);

#endif
