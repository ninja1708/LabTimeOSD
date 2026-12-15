#pragma once
#include <stdint.h>

// The XIAO ESP32-C5's yellow user LED (GPIO27, active low):
//   slow blink   waiting for the server (nothing has talked to it over USB)
//   steady on    the server (or mp.py) is connected
//   fast blink   commands arriving
//   double flash the radio didn't come up
namespace statusled {
// Pure pattern logic. Error takes priority.
inline bool level(uint32_t ms, bool connected, bool traffic, bool error, bool enabled) {
    if (!enabled) return false;
    if (error) return ms % 1500 < 100 || (ms % 1500 >= 200 && ms % 1500 < 300);
    if (traffic) return ms % 200 < 100;
    return connected || ms % 1000 < 200;
}
void begin();
void update(bool connected, bool error);
void activity();
void enable(bool on);
}
