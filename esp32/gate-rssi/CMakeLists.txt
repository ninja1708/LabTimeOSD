# gate-rssi: ESP A of the two-board gate (XIAO ESP32-C5, ESP-IDF project,
# PlatformIO framework = espidf).
cmake_minimum_required(VERSION 3.16)

set(PROJECT_VER "0.1.0+xiaoc5-gate")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(gate_rssi)