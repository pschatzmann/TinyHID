# ESP-IDF project: Bluetooth Classic HID host or device on the original ESP32.
#   . $IDF_PATH/export.sh && idf.py set-target esp32 && idf.py build flash monitor
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(idf-classic-bt)
