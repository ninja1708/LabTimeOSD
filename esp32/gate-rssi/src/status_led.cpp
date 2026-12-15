#include "status_led.h"

#include <atomic>

#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace statusled {
namespace {
constexpr gpio_num_t kPin = GPIO_NUM_27;   // XIAO ESP32-C5 user LED, active low
std::atomic<unsigned> state{0};
std::atomic<uint32_t> lastActivity{0};
std::atomic<bool> hasActivity{false}, enabled{true};
uint32_t millis() { return (uint32_t)(esp_timer_get_time() / 1000); }

void task(void*) {
    gpio_set_level(kPin, 1);
    gpio_set_direction(kPin, GPIO_MODE_OUTPUT);
    int previous = -1;
    for (;;) {
        uint32_t ms = millis();
        unsigned flags = state.load(std::memory_order_relaxed);
        bool connected = flags & 1;
        bool traffic = connected && hasActivity.load(std::memory_order_relaxed) &&
                       ms - lastActivity.load(std::memory_order_relaxed) < 500;
        int on = level(ms, connected, traffic, flags & 2, enabled.load(std::memory_order_relaxed));
        if (previous != on) {
            gpio_set_level(kPin, !on);
            previous = on;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
}  // namespace

// Above the scanner, so the pattern keeps going during scan bursts.
void begin() { xTaskCreate(task, "status_led", 2048, nullptr, 11, nullptr); }
void update(bool connected, bool error) {
    state.store((connected ? 1u : 0u) | (error ? 2u : 0u), std::memory_order_relaxed);
}
void activity() {
    lastActivity.store(millis(), std::memory_order_relaxed);
    hasActivity.store(true, std::memory_order_relaxed);
}
void enable(bool on) { enabled.store(on, std::memory_order_relaxed); }
}  // namespace statusled
