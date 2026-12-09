#pragma once
/**
 * @file HIDEvent.h
 * @brief The event that travels from inputs through the bridge to outputs.
 */
#include "Platform.h"

/**
 * @brief All classes of TinyHID: the HIDBridge, its inputs and outputs, and the event types.
 *
 * TinyHID.h makes the namespace available with `using namespace thid;`;
 * define THID_NO_USING_NAMESPACE to prevent that.
 */
namespace thid {

/// Kind of an HIDEvent. The numeric values are part of the stream protocol: do not reorder.
enum class EventType : uint8_t {
  None = 0,
  Keyboard = 1,       ///< full keyboard state of one device (boot report layout)
  Mouse = 2,          ///< relative movement (or absolute position) and button state
  Consumer = 3,       ///< pressed consumer usage (volume, play ...), 0 = released
  Gamepad = 4,        ///< full gamepad state
  Raw = 5,            ///< unchanged input report of a device (raw passthrough)
  Descriptor = 6,     ///< part of the report descriptor of a device (raw passthrough)
  DeviceAdded = 7,    ///< a device was connected
  DeviceRemoved = 8,  ///< a device was disconnected: its keys/buttons are released
  ReleaseAll = 9,     ///< release everything that came from this source (e.g. link lost)
  Count = 10
};

/// Bit for `type` in a routing/type mask.
constexpr uint16_t eventMask(EventType type) { return (uint16_t)(1u << (uint8_t)type); }
/// Mask with all event types.
constexpr uint16_t kAllEvents = 0xFFFF;
/// Mask of the normalized events (no raw passthrough).
constexpr uint16_t kNormalizedEvents = eventMask(EventType::Keyboard) | eventMask(EventType::Mouse) |
                                       eventMask(EventType::Consumer) | eventMask(EventType::Gamepad) |
                                       eventMask(EventType::DeviceAdded) | eventMask(EventType::DeviceRemoved) |
                                       eventMask(EventType::ReleaseAll);
/// Mask of the raw passthrough events.
constexpr uint16_t kRawEvents = eventMask(EventType::Raw) | eventMask(EventType::Descriptor) |
                                eventMask(EventType::DeviceAdded) | eventMask(EventType::DeviceRemoved) |
                                eventMask(EventType::ReleaseAll);

/// How a device is connected.
enum class Transport : uint8_t { Unknown = 0, USB, BLE, BTClassic, Stream, CH9350, Linux, Virtual, PS2 };

/// Device kinds, used as bits in DeviceData::kinds.
enum DeviceKind : uint8_t { KindKeyboard = 1, KindMouse = 2, KindConsumer = 4, KindGamepad = 8 };

/// Keyboard modifier bits (HID boot report byte 0).
enum KeyModifier : uint8_t {
  ModLeftCtrl = 0x01,
  ModLeftShift = 0x02,
  ModLeftAlt = 0x04,
  ModLeftGui = 0x08,
  ModRightCtrl = 0x10,
  ModRightShift = 0x20,
  ModRightAlt = 0x40,
  ModRightGui = 0x80
};

/// Mouse buttons (bits of MouseData::buttons).
enum MouseButton : uint8_t { ButtonLeft = 1, ButtonRight = 2, ButtonMiddle = 4, ButtonBack = 8, ButtonForward = 16 };

/// Full key state of a keyboard: modifier bits and up to 6 pressed HID key usages (page 0x07).
struct KeyboardData {
  uint8_t modifiers;
  uint8_t keys[6];
};

/// Mouse report. Relative: x/y are movements. Absolute: x/y are positions 0..32767.
struct MouseData {
  uint8_t buttons;
  uint8_t absolute;
  int16_t x;
  int16_t y;
  int16_t wheel;
  int16_t pan;
};

/// Currently pressed consumer control usage (page 0x0C), 0 when released.
struct ConsumerData {
  uint16_t usage;
};

/// Hat switch value for "centered".
constexpr uint8_t kHatCentered = 8;

/// Gamepad state: axes X, Y, Z, Rx, Ry, Rz scaled to -32767..32767, hat 0..7 (N, NE, ... NW) or 8, 32 buttons.
struct GamepadData {
  int16_t axes[6];
  uint8_t hat;
  uint32_t buttons;
};

/// An input report as received from the device (without the report id byte).
struct RawData {
  uint8_t reportId;
  uint8_t len;
  uint8_t data[THID_RAW_MAX];
};

/// Bytes of a report descriptor carried by one Descriptor event.
constexpr uint8_t kDescriptorChunk = 48;

/// One chunk of a report descriptor; the chunks of a device are sent in order.
struct DescriptorData {
  uint16_t offset;
  uint16_t total;
  uint8_t len;
  uint8_t data[kDescriptorChunk];
};

/// Information about a connected device.
struct DeviceData {
  Transport transport;
  uint8_t kinds;  ///< DeviceKind bits, 0 when unknown
  uint16_t vid;
  uint16_t pid;
  char name[24];
};

/**
 * @brief One HID event: tagged union with fixed size (no heap).
 *
 * `source` is the index of the input in the HIDBridge that produced it (set by the bridge),
 * `device` distinguishes several devices of one input (e.g. two USB keyboards).
 */
struct HIDEvent {
  EventType type = EventType::None;
  uint8_t source = 0;
  uint8_t device = 0;
  uint8_t flags = 0;
  union {
    KeyboardData keyboard;
    MouseData mouse;
    ConsumerData consumer;
    GamepadData gamepad;
    RawData raw;
    DescriptorData descriptor;
    DeviceData info;
  };

  /// Creates an empty event (all fields zero).
  HIDEvent() { memset((void*)this, 0, sizeof(HIDEvent)); }

  /// Unique id of the device that produced the event (source and device).
  uint16_t deviceKey() const { return (uint16_t)((source << 8) | device); }

  /// Creates a keyboard event (modifiers and up to 6 pressed keys).
  static HIDEvent makeKeyboard(uint8_t modifiers, const uint8_t keys[6], uint8_t device = 0) {
    HIDEvent e;
    e.type = EventType::Keyboard;
    e.device = device;
    e.keyboard.modifiers = modifiers;
    if (keys) memcpy(e.keyboard.keys, keys, 6);
    return e;
  }
  /// Creates a relative mouse event.
  static HIDEvent makeMouse(uint8_t buttons, int16_t dx, int16_t dy, int16_t wheel = 0, int16_t pan = 0,
                            uint8_t device = 0) {
    HIDEvent e;
    e.type = EventType::Mouse;
    e.device = device;
    e.mouse.buttons = buttons;
    e.mouse.x = dx;
    e.mouse.y = dy;
    e.mouse.wheel = wheel;
    e.mouse.pan = pan;
    return e;
  }
  /// Absolute pointer: x, y in 0..32767.
  static HIDEvent makeAbsMouse(uint8_t buttons, int16_t x, int16_t y, int16_t wheel = 0, uint8_t device = 0) {
    HIDEvent e = makeMouse(buttons, x, y, wheel, 0, device);
    e.mouse.absolute = 1;
    return e;
  }
  /// Creates a consumer control event (usage 0 = released).
  static HIDEvent makeConsumer(uint16_t usage, uint8_t device = 0) {
    HIDEvent e;
    e.type = EventType::Consumer;
    e.device = device;
    e.consumer.usage = usage;
    return e;
  }
  /// Creates a gamepad event.
  static HIDEvent makeGamepad(const int16_t axes[6], uint8_t hat, uint32_t buttons, uint8_t device = 0) {
    HIDEvent e;
    e.type = EventType::Gamepad;
    e.device = device;
    if (axes) memcpy(e.gamepad.axes, axes, sizeof(e.gamepad.axes));
    e.gamepad.hat = hat;
    e.gamepad.buttons = buttons;
    return e;
  }
  /// Creates a Raw event with an original report.
  static HIDEvent makeRaw(uint8_t reportId, const uint8_t* data, size_t len, uint8_t device = 0) {
    HIDEvent e;
    e.type = EventType::Raw;
    e.device = device;
    e.raw.reportId = reportId;
    if (len > THID_RAW_MAX) len = THID_RAW_MAX;
    e.raw.len = (uint8_t)len;
    if (data && len) memcpy(e.raw.data, data, len);
    return e;
  }
  /// Creates the event that announces a new device.
  static HIDEvent makeDeviceAdded(Transport transport, uint8_t kinds, uint16_t vid, uint16_t pid, const char* name,
                                  uint8_t device = 0) {
    HIDEvent e;
    e.type = EventType::DeviceAdded;
    e.device = device;
    e.info.transport = transport;
    e.info.kinds = kinds;
    e.info.vid = vid;
    e.info.pid = pid;
    if (name) {
      strncpy(e.info.name, name, sizeof(e.info.name) - 1);
      e.info.name[sizeof(e.info.name) - 1] = 0;
    }
    return e;
  }
  /// Creates the event that reports a disconnected device.
  static HIDEvent makeDeviceRemoved(uint8_t device = 0) {
    HIDEvent e;
    e.type = EventType::DeviceRemoved;
    e.device = device;
    return e;
  }
  /// Creates the event that releases all keys and buttons.
  static HIDEvent makeReleaseAll() {
    HIDEvent e;
    e.type = EventType::ReleaseAll;
    return e;
  }
};

/// Readable name of an event type.
inline const char* toString(EventType t) {
  switch (t) {
    case EventType::Keyboard: return "keyboard";
    case EventType::Mouse: return "mouse";
    case EventType::Consumer: return "consumer";
    case EventType::Gamepad: return "gamepad";
    case EventType::Raw: return "raw";
    case EventType::Descriptor: return "descriptor";
    case EventType::DeviceAdded: return "added";
    case EventType::DeviceRemoved: return "removed";
    case EventType::ReleaseAll: return "release-all";
    default: return "none";
  }
}

/// Readable name of a transport.
inline const char* toString(Transport t) {
  switch (t) {
    case Transport::USB: return "usb";
    case Transport::BLE: return "ble";
    case Transport::BTClassic: return "bt";
    case Transport::Stream: return "stream";
    case Transport::CH9350: return "ch9350";
    case Transport::Linux: return "linux";
    case Transport::Virtual: return "virtual";
    case Transport::PS2: return "ps2";
    default: return "unknown";
  }
}

/// Receiver of events (implemented by HIDBridge; inputs call it).
class HIDEventSink {
 public:
  virtual ~HIDEventSink() = default;
  /// Called for every event.
  virtual void onEvent(const HIDEvent& event) = 0;
};

}  // namespace thid
