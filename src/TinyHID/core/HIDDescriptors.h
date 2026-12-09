#pragma once
/**
 * @file HIDDescriptors.h
 * @brief The report descriptor used by all HID outputs (USB, BLE, Bluetooth, uhid)
 * and the functions that build its reports.
 *
 * | Report id | Content | Bytes |
 * |---|---|---|
 * | 1 | keyboard: modifiers, reserved, 6 keys (LED output report) | 8 |
 * | 2 | mouse: 5 buttons, X, Y (int16, relative), wheel, pan (int8) | 7 |
 * | 3 | consumer control: one 16 bit usage | 2 |
 * | 4 | absolute pointer: 5 buttons, X, Y (0..32767), wheel | 6 |
 * | 5 | gamepad: X Y Z Rx Ry Rz (int16), hat (4 bit), 32 buttons | 17 |
 */
#include "HIDEvent.h"

namespace thid {

/// Report ids of the composite descriptor.
enum ReportId : uint8_t { ReportKeyboard = 1, ReportMouse = 2, ReportConsumer = 3, ReportAbsMouse = 4, ReportGamepad = 5 };

/// Sizes of the reports (without report id).
enum ReportSize : uint8_t {
  KeyboardReportSize = 8,
  MouseReportSize = 7,
  ConsumerReportSize = 2,
  AbsMouseReportSize = 6,
  GamepadReportSize = 17
};

/// Parts of the composite descriptor, as bits for buildReportDescriptor().
enum DescriptorPart : uint8_t {
  PartKeyboard = 1,
  PartMouse = 2,
  PartConsumer = 4,
  PartAbsMouse = 8,
  PartGamepad = 16,
  PartAll = 31,
  PartKeyboardMouse = PartKeyboard | PartMouse | PartConsumer
};

/// Report descriptor parts that buildReportDescriptor() combines into one composite descriptor.
namespace descriptors {

/// Boot compatible keyboard: modifiers, 6 keys, LED output report.
static const uint8_t keyboard[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop)
    0x09, 0x06,        // Usage (Keyboard)
    0xA1, 0x01,        // Collection (Application)
    0x85, ReportKeyboard,
    0x05, 0x07,        //   Usage Page (Keyboard)
    0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08,
    0x81, 0x02,        //   Input (Data,Var,Abs): modifiers
    0x95, 0x01, 0x75, 0x08,
    0x81, 0x01,        //   Input (Const): reserved
    0x95, 0x05, 0x75, 0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05,
    0x91, 0x02,        //   Output (Data,Var,Abs): LEDs
    0x95, 0x01, 0x75, 0x03,
    0x91, 0x01,        //   Output (Const): padding
    0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x05, 0x07, 0x19, 0x00, 0x2A, 0xFF, 0x00,
    0x81, 0x00,        //   Input (Data,Array): keys
    0xC0               // End Collection
};

/// Relative mouse: 5 buttons, 16 bit X/Y, wheel and horizontal pan.
static const uint8_t mouse[] = {
    0x05, 0x01, 0x09, 0x02,  // Usage Page (Generic Desktop), Usage (Mouse)
    0xA1, 0x01,              // Collection (Application)
    0x85, ReportMouse,
    0x09, 0x01, 0xA1, 0x00,  //   Usage (Pointer), Collection (Physical)
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01,
    0x81, 0x02,              //     Input: 5 buttons
    0x95, 0x01, 0x75, 0x03,
    0x81, 0x01,              //     Input (Const): padding
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x02,
    0x81, 0x06,              //     Input (Data,Var,Rel): X, Y
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01,
    0x81, 0x06,              //     Input (Data,Var,Rel): wheel
    0x05, 0x0C, 0x0A, 0x38, 0x02, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01,
    0x81, 0x06,              //     Input (Data,Var,Rel): AC Pan
    0xC0, 0xC0               //   End Collection, End Collection
};

/// Consumer control (media keys): one 16 bit usage.
static const uint8_t consumer[] = {
    0x05, 0x0C, 0x09, 0x01,  // Usage Page (Consumer), Usage (Consumer Control)
    0xA1, 0x01,              // Collection (Application)
    0x85, ReportConsumer,
    0x15, 0x00, 0x26, 0xFF, 0x03, 0x19, 0x00, 0x2A, 0xFF, 0x03, 0x75, 0x10, 0x95, 0x01,
    0x81, 0x00,              //   Input (Data,Array)
    0xC0                     // End Collection
};

/// Absolute mouse (touch screen, tablet): 5 buttons, X/Y in 0..32767, wheel.
static const uint8_t absMouse[] = {
    0x05, 0x01, 0x09, 0x02,  // Usage Page (Generic Desktop), Usage (Mouse)
    0xA1, 0x01,              // Collection (Application)
    0x85, ReportAbsMouse,
    0x09, 0x01, 0xA1, 0x00,  //   Usage (Pointer), Collection (Physical)
    0x05, 0x09, 0x19, 0x01, 0x29, 0x05, 0x15, 0x00, 0x25, 0x01, 0x95, 0x05, 0x75, 0x01,
    0x81, 0x02,              //     Input: 5 buttons
    0x95, 0x01, 0x75, 0x03,
    0x81, 0x01,              //     Input (Const): padding
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x15, 0x00, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x02,
    0x81, 0x02,              //     Input (Data,Var,Abs): X, Y
    0x09, 0x38, 0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x01,
    0x81, 0x06,              //     Input (Data,Var,Rel): wheel
    0xC0, 0xC0               //   End Collection, End Collection
};

/// Gamepad: 6 axes, hat switch, 32 buttons.
static const uint8_t gamepad[] = {
    0x05, 0x01, 0x09, 0x05,  // Usage Page (Generic Desktop), Usage (Game Pad)
    0xA1, 0x01,              // Collection (Application)
    0x85, ReportGamepad,
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x33, 0x09, 0x34, 0x09, 0x35,
    0x16, 0x01, 0x80, 0x26, 0xFF, 0x7F, 0x75, 0x10, 0x95, 0x06,
    0x81, 0x02,              //   Input (Data,Var,Abs): 6 axes
    0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46, 0x3B, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01,
    0x81, 0x42,              //   Input (Data,Var,Abs,Null): hat
    0x65, 0x00, 0x45, 0x00, 0x75, 0x04, 0x95, 0x01,
    0x81, 0x01,              //   Input (Const): padding
    0x05, 0x09, 0x19, 0x01, 0x29, 0x20, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x20,
    0x81, 0x02,              //   Input: 32 buttons
    0xC0                     // End Collection
};

}  // namespace descriptors

/// Size of the descriptor buildReportDescriptor() creates for `parts`.
constexpr size_t reportDescriptorSize(uint8_t parts = PartAll) {
  size_t n = 0;
  if (parts & PartKeyboard) n += sizeof(descriptors::keyboard);
  if (parts & PartMouse) n += sizeof(descriptors::mouse);
  if (parts & PartConsumer) n += sizeof(descriptors::consumer);
  if (parts & PartAbsMouse) n += sizeof(descriptors::absMouse);
  if (parts & PartGamepad) n += sizeof(descriptors::gamepad);
  return n;
}

/// Size of the complete composite descriptor (use it for buffers).
constexpr size_t kMaxReportDescriptorSize = reportDescriptorSize(PartAll);

/// Writes the composite descriptor with the selected parts to `buf`; returns its length (0 if too small).
inline size_t buildReportDescriptor(uint8_t* buf, size_t size, uint8_t parts = PartAll) {
  if (size < reportDescriptorSize(parts)) return 0;
  size_t n = 0;
  auto add = [&](const uint8_t* d, size_t len) {
    memcpy(buf + n, d, len);
    n += len;
  };
  if (parts & PartKeyboard) add(descriptors::keyboard, sizeof(descriptors::keyboard));
  if (parts & PartMouse) add(descriptors::mouse, sizeof(descriptors::mouse));
  if (parts & PartConsumer) add(descriptors::consumer, sizeof(descriptors::consumer));
  if (parts & PartAbsMouse) add(descriptors::absMouse, sizeof(descriptors::absMouse));
  if (parts & PartGamepad) add(descriptors::gamepad, sizeof(descriptors::gamepad));
  return n;
}

/// Parts of the descriptor that are needed for the events in `typeMask`.
inline uint8_t partsForEvents(uint16_t typeMask) {
  uint8_t p = 0;
  if (typeMask & eventMask(EventType::Keyboard)) p |= PartKeyboard;
  if (typeMask & eventMask(EventType::Mouse)) p |= PartMouse | PartAbsMouse;
  if (typeMask & eventMask(EventType::Consumer)) p |= PartConsumer;
  if (typeMask & eventMask(EventType::Gamepad)) p |= PartGamepad;
  return p;
}

/// Builds the reports of the composite descriptor (little endian, without report id).
namespace reports {

/// Limits `v` to `lo`..`hi`.
inline int16_t clamp16(int32_t v, int32_t lo, int32_t hi) { return (int16_t)(v < lo ? lo : (v > hi ? hi : v)); }
/// Writes `v` as 16 bit little endian value.
inline void put16(uint8_t* p, int32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
}

/// Builds the keyboard report; returns its length.
inline size_t keyboard(const KeyboardData& k, uint8_t out[KeyboardReportSize]) {
  out[0] = k.modifiers;
  out[1] = 0;
  memcpy(out + 2, k.keys, 6);
  return KeyboardReportSize;
}

/// Builds the relative mouse report (moves are clamped); returns its length.
inline size_t mouse(uint8_t buttons, int32_t dx, int32_t dy, int32_t wheel, int32_t pan, uint8_t out[MouseReportSize]) {
  out[0] = buttons & 0x1F;
  put16(out + 1, clamp16(dx, -32767, 32767));
  put16(out + 3, clamp16(dy, -32767, 32767));
  out[5] = (uint8_t)(int8_t)clamp16(wheel, -127, 127);
  out[6] = (uint8_t)(int8_t)clamp16(pan, -127, 127);
  return MouseReportSize;
}

/// Builds the consumer control report; returns its length.
inline size_t consumer(uint16_t usage, uint8_t out[ConsumerReportSize]) {
  put16(out, usage);
  return ConsumerReportSize;
}

/// Builds the absolute mouse report (x/y in 0..32767); returns its length.
inline size_t absMouse(uint8_t buttons, int32_t x, int32_t y, int32_t wheel, uint8_t out[AbsMouseReportSize]) {
  out[0] = buttons & 0x1F;
  put16(out + 1, clamp16(x, 0, 32767));
  put16(out + 3, clamp16(y, 0, 32767));
  out[5] = (uint8_t)(int8_t)clamp16(wheel, -127, 127);
  return AbsMouseReportSize;
}

/// Builds the gamepad report; returns its length.
inline size_t gamepad(const GamepadData& g, uint8_t out[GamepadReportSize]) {
  for (int i = 0; i < 6; i++) put16(out + 2 * i, clamp16(g.axes[i], -32767, 32767));
  out[12] = g.hat <= 7 ? g.hat : 0x0F;  // out of range = null state (centered)
  out[13] = (uint8_t)(g.buttons & 0xFF);
  out[14] = (uint8_t)((g.buttons >> 8) & 0xFF);
  out[15] = (uint8_t)((g.buttons >> 16) & 0xFF);
  out[16] = (uint8_t)((g.buttons >> 24) & 0xFF);
  return GamepadReportSize;
}

}  // namespace reports
}  // namespace thid
