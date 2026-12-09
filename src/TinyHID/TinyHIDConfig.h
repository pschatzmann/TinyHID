#pragma once
/**
 * @file TinyHIDConfig.h
 * @brief Compile time settings and platform detection. Every value can be
 * overridden with a -D build flag or a \#define before including TinyHID.h.
 */

// ---------------------------------------------------------------- platform
#if defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
#define THID_PLATFORM_ESP32 1
#elif defined(ARDUINO_ARCH_MBED)
/// Arduino Mbed OS cores (Nano 33 BLE, Nano RP2040 Connect, Portenta ...)
#define THID_PLATFORM_MBED 1
#elif defined(ARDUINO_ARCH_RP2040)
#define THID_PLATFORM_RP2040 1
#elif defined(__linux__) && !defined(ARDUINO)
#define THID_PLATFORM_LINUX 1
#endif

#ifndef THID_PLATFORM_ESP32
#define THID_PLATFORM_ESP32 0
#endif
#ifndef THID_PLATFORM_RP2040
#define THID_PLATFORM_RP2040 0
#endif
#ifndef THID_PLATFORM_LINUX
#define THID_PLATFORM_LINUX 0
#endif
#ifndef THID_PLATFORM_MBED
#define THID_PLATFORM_MBED 0
#endif

// ---------------------------------------------------------------- sizes
/// Number of events the bridge queue holds (events from callbacks wait here for loop()).
#ifndef THID_QUEUE_SIZE
#define THID_QUEUE_SIZE 32
#endif

/// Maximum number of inputs and outputs that can be added to one HIDBridge.
#ifndef THID_MAX_INPUTS
#define THID_MAX_INPUTS 8
#endif
#ifndef THID_MAX_OUTPUTS
#define THID_MAX_OUTPUTS 8
#endif

/// Largest raw HID report that is forwarded (bytes, without report id).
#ifndef THID_RAW_MAX
#define THID_RAW_MAX 64
#endif

/// Largest HID report descriptor that is parsed or forwarded.
#ifndef THID_MAX_DESCRIPTOR
#define THID_MAX_DESCRIPTOR 1024
#endif

/// Number of devices (keyboards, mice ...) whose state an output merges.
#ifndef THID_MAX_DEVICE_STATES
#define THID_MAX_DEVICE_STATES 8
#endif

/// Fields the report parser keeps per descriptor.
#ifndef THID_PARSER_MAX_FIELDS
#define THID_PARSER_MAX_FIELDS 64
#endif

/// Explicit usages stored per main item in the report parser.
#ifndef THID_PARSER_MAX_USAGES
#define THID_PARSER_MAX_USAGES 16
#endif

/// Default interval (ms) of the heartbeat frames written by StreamOutput (0 = off).
#ifndef THID_STREAM_HEARTBEAT_MS
#define THID_STREAM_HEARTBEAT_MS 1000
#endif

/// Default time (ms) without frames after which a StreamInput releases all keys (0 = off).
#ifndef THID_STREAM_TIMEOUT_MS
#define THID_STREAM_TIMEOUT_MS 3500
#endif

/// Bytes a StreamInput reads per loop() call at most.
#ifndef THID_STREAM_READ_CHUNK
#define THID_STREAM_READ_CHUNK 256
#endif
