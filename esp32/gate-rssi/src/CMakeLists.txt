set(srcs "main.cpp" "dump.cpp" "radio.cpp" "meter.cpp" "frame.cpp" "link.cpp" "status_led.cpp" "laps.cpp")
set(reqs esp_wifi esp_phy nvs_flash esp_event esp_timer heap esp_driver_usb_serial_jtag esp_driver_gpio
    esp_driver_uart)

idf_component_register(SRCS ${srcs} INCLUDE_DIRS "." PRIV_REQUIRES ${reqs})