#pragma once
#include "Arduino.h"

// A new value on every call, so a caller that draws twice is seen.
inline uint32_t esp_random() { return host::random_value++; }
