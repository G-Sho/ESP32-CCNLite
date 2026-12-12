#pragma once

#if __has_include("espnow_config.local.h")
#include "espnow_config.local.h"
#else

namespace espnow_config {

// Copy this namespace to espnow_config.local.h and set the STA MACs there.
constexpr char consumer_mac[] = "00:00:00:00:00:00";
constexpr char producer_mac[] = "00:00:00:00:00:00";
constexpr unsigned channel = 1;

}

#endif
