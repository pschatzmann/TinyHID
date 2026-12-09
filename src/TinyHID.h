#pragma once
/**
 * @file TinyHID.h
 * @brief Header-only HID bridge: keyboard, mouse, consumer and gamepad events from BLE,
 * Bluetooth Classic, USB, CH9350 modules, PS/2 keyboards and mice or any Stream to BLE, Bluetooth, USB, CH9350 or a Stream.
 *
 * Includes the platform independent part and the ports that are available on the
 * current target. Platform ports are opt-in where they pull in large libraries:
 * include their header directly (see README), e.g. "TinyHID/ports/esp32/NimBLEHIDInput.h".
 */
#include "TinyHID/TinyHIDConfig.h"
#include "TinyHID/core/CallbackOutput.h"
#include "TinyHID/core/HIDBridge.h"
#include "TinyHID/core/HIDDescriptors.h"
#include "TinyHID/core/HIDEvent.h"
#include "TinyHID/core/HIDInput.h"
#include "TinyHID/core/HIDOutput.h"
#include "TinyHID/core/HIDReportParser.h"
#include "TinyHID/core/InputState.h"
#include "TinyHID/core/KeyboardTextSink.h"
#include "TinyHID/core/Logger.h"
#include "TinyHID/core/PrintOutput.h"
#include "TinyHID/core/ReportOutput.h"
#include "TinyHID/stream/FrameCodec.h"
#include "TinyHID/stream/LoopbackStream.h"
#include "TinyHID/stream/StreamInput.h"
#include "TinyHID/stream/StreamOutput.h"
#include "TinyHID/ch9350/CH9350Input.h"
#include "TinyHID/ch9350/CH9350Output.h"
#include "TinyHID/ps2/PS2KeyboardInput.h"
#include "TinyHID/ps2/PS2MouseInput.h"

#if THID_PLATFORM_LINUX
#include "TinyHID/linux/LinuxDeviceFinder.h"
#include "TinyHID/linux/LinuxEvdevInput.h"
#include "TinyHID/linux/LinuxHidrawInput.h"
#include "TinyHID/linux/LinuxUHIDOutput.h"
#include "TinyHID/linux/LinuxUInputOutput.h"
#include "TinyHID/linux/PosixStreams.h"
#endif

#ifndef THID_NO_USING_NAMESPACE
using namespace thid;
#endif
