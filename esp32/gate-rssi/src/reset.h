// A whole-chip restart. esp_restart() resets only the CPU side: the radio
// keeps what the timer's scanner set (TX powered down, PLL retuned), and the
// set-up mode's access point then hangs in esp_wifi_start(). A system reset
// starts the modem from scratch too.
#pragma once
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

inline void fullReset() {
    vTaskDelay(pdMS_TO_TICKS(50));   // let USB output and flash writes finish
    esp_rom_software_reset_system();
}
