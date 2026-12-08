#pragma once
/**
 * @file Platform.h
 * @brief Pulls in Arduino.h, or the small Arduino replacement when built on Linux with CMake.
 */
#include "../TinyHIDConfig.h"

#if defined(ARDUINO)
#include <Arduino.h>
#else
#include "../linux/ArduinoShim.h"
#endif

#include <stdint.h>
#include <stddef.h>
#include <string.h>
