// Load upstream defaults first, before any structure declarations.
#include "ccnl-defs.h"
#undef CCNL_MAX_INTERFACES
#undef CCNL_MAX_IF_QLEN
#undef CCNL_MAX_PACKET_SIZE
#undef CCNL_MAX_NAME_COMP
#define CCNL_MAX_INTERFACES MEM_INTERFACES
#define CCNL_MAX_IF_QLEN MEM_IF_QLEN
#define CCNL_MAX_PACKET_SIZE MEM_PACKET_SIZE
#define CCNL_MAX_NAME_COMP MEM_NAME_COMP
#if MEM_INTERFACES < 1 || MEM_IF_QLEN < 1 || MEM_PACKET_SIZE < 44 || MEM_NAME_COMP < 3
#error "Limits too small for memory experiment"
#endif
