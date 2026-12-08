#pragma once
#include "Arduino.h"

inline uint32_t esp_random() { return host::random_value; }
