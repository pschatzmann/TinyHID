#pragma once
/**
 * @file HIDReportParser.h
 * @brief Parses an HID report descriptor and converts input reports into normalized events.
 */
#include "HIDEvent.h"

namespace thid {

/// HID usage pages and usages used by the parser.
namespace hidusage {
constexpr uint16_t PageGenericDesktop = 0x01; ///< Usage page Generic Desktop.
constexpr uint16_t PageKeyboard = 0x07;       ///< Usage page Keyboard/Keypad.
constexpr uint16_t PageButton = 0x09;         ///< Usage page Button.
constexpr uint16_t PageConsumer = 0x0C;       ///< Usage page Consumer.
constexpr uint16_t Pointer = 0x01;            ///< Generic Desktop: Pointer.
constexpr uint16_t Mouse = 0x02;              ///< Generic Desktop: Mouse.
constexpr uint16_t Joystick = 0x04;           ///< Generic Desktop: Joystick.
constexpr uint16_t GamePad = 0x05;            ///< Generic Desktop: Game Pad.
constexpr uint16_t Keyboard = 0x06;           ///< Generic Desktop: Keyboard.
constexpr uint16_t Keypad = 0x07;             ///< Generic Desktop: Keypad.
constexpr uint16_t MultiAxis = 0x08;          ///< Generic Desktop: Multi-axis Controller.
constexpr uint16_t X = 0x30;                  ///< Generic Desktop: X axis.
constexpr uint16_t Y = 0x31;                  ///< Generic Desktop: Y axis.
constexpr uint16_t Z = 0x32;                  ///< Generic Desktop: Z axis.
constexpr uint16_t Rx = 0x33;                 ///< Generic Desktop: X rotation.
constexpr uint16_t Ry = 0x34;                 ///< Generic Desktop: Y rotation.
constexpr uint16_t Rz = 0x35;                 ///< Generic Desktop: Z rotation.
constexpr uint16_t Wheel = 0x38;              ///< Generic Desktop: Wheel.
constexpr uint16_t HatSwitch = 0x39;          ///< Generic Desktop: Hat Switch.
constexpr uint16_t ConsumerControl = 0x01;    ///< Consumer: Consumer Control.
constexpr uint16_t ACPan = 0x238;             ///< Consumer: AC Pan (horizontal scroll).
}  // namespace hidusage

/**
 * @brief HID report descriptor parser and report decoder.
 *
 * parse() reads the descriptor once; decode() turns each input report into up to four
 * events (keyboard, mouse, consumer, gamepad) according to the application collections
 * of the descriptor. Supported:
 * - keyboards: modifiers, key arrays and bitmap (NKRO) keys
 * - mice: buttons, relative or absolute X/Y, wheel, AC pan
 * - joysticks/gamepads: X, Y, Z, Rx, Ry, Rz, hat switch, up to 32 buttons
 * - consumer controls: array or bitmap usages
 *
 * Without descriptor (or after setBootKeyboard() / setBootMouse()) the boot protocol layout is used.
 */
class HIDReportParser {
 public:
  /// Kind of an application collection.
  enum class AppKind : uint8_t { None, Keyboard, Mouse, Gamepad, Consumer, Other };

  /// Parses a report descriptor; returns false if it is malformed or has no known input fields.
  bool parse(const uint8_t* desc, size_t len) {
    reset();
    Global g{};
    Global stack[4];
    int stackDepth = 0;
    Local l{};
    int depth = 0;
    AppKind app = AppKind::None;
    bool ok = true;

    size_t i = 0;
    while (i < len) {
      uint8_t prefix = desc[i++];
      if (prefix == 0xFE) {  // long item: skip
        if (i + 2 > len) break;
        uint8_t dataSize = desc[i];
        i += 2 + dataSize;
        continue;
      }
      uint8_t size = prefix & 0x03;
      if (size == 3) size = 4;
      uint8_t type = (prefix >> 2) & 0x03;
      uint8_t tag = (prefix >> 4) & 0x0F;
      if (i + size > len) {
        ok = false;
        break;
      }
      uint32_t uval = 0;
      for (uint8_t b = 0; b < size; b++) uval |= (uint32_t)desc[i + b] << (8 * b);
      int32_t sval = (int32_t)uval;
      if (size == 1) sval = (int8_t)uval;
      if (size == 2) sval = (int16_t)uval;
      i += size;

      switch (type) {
        case 0:  // main
          if (tag == 0x8) {  // Input
            addInput(g, l, (uint8_t)uval, app);
          } else if (tag == 0x9 || tag == 0xB) {  // Output, Feature: no influence on input offsets
          } else if (tag == 0xA) {  // Collection
            if (depth == 0 && uval == 0x01) app = classify(l, g.usagePage);
            depth++;
          } else if (tag == 0xC) {  // End Collection
            if (depth > 0) depth--;
            if (depth == 0) app = AppKind::None;
          }
          l = Local{};
          break;
        case 1:  // global
          switch (tag) {
            case 0x0: g.usagePage = (uint16_t)uval; break;
            case 0x1: g.logMin = sval; g.logMinUnsigned = uval; break;
            case 0x2: g.logMax = sval; g.logMaxUnsigned = uval; break;
            case 0x7: g.reportSize = (uint8_t)uval; break;
            case 0x8: g.reportId = (uint8_t)uval; usesReportIds_ = true; break;
            case 0x9: g.reportCount = (uint16_t)uval; break;
            case 0xA: if (stackDepth < 4) stack[stackDepth++] = g; break;
            case 0xB: if (stackDepth > 0) g = stack[--stackDepth]; break;
            default: break;
          }
          break;
        case 2:  // local
          switch (tag) {
            case 0x0:
              if (l.count < THID_PARSER_MAX_USAGES) l.usages[l.count++] = size == 4 ? uval : (uval & 0xFFFF);
              break;
            case 0x1: l.min = size == 4 ? uval : (uval & 0xFFFF); l.hasMin = true; break;
            case 0x2: l.max = size == 4 ? uval : (uval & 0xFFFF); l.hasMax = true; break;
            default: break;
          }
          break;
        default:
          break;
      }
    }
    parsed_ = ok && fieldCount_ > 0;
    return parsed_;
  }

  /// Uses the 8 byte boot keyboard layout (no descriptor needed).
  void setBootKeyboard() {
    reset();
    boot_ = AppKind::Keyboard;
  }
  /// Uses the boot mouse layout: buttons, X, Y [, wheel] (no descriptor needed).
  void setBootMouse() {
    reset();
    boot_ = AppKind::Mouse;
  }

  /// Forgets the parsed descriptor.
  void reset() {
    fieldCount_ = 0;
    poolUsed_ = 0;
    idCount_ = 0;
    usesReportIds_ = false;
    parsed_ = false;
    boot_ = AppKind::None;
    kinds_ = 0;
  }

  /// True after a successful parse() or setBoot*().
  bool valid() const { return parsed_ || boot_ != AppKind::None; }
  /// True if the reports start with a report id byte.
  bool usesReportIds() const { return usesReportIds_; }
  /// DeviceKind bits of the application collections found.
  uint8_t kinds() const {
    if (boot_ == AppKind::Keyboard) return KindKeyboard;
    if (boot_ == AppKind::Mouse) return KindMouse;
    return kinds_;
  }
  /// Number of fields found in the descriptor.
  size_t fieldCount() const { return fieldCount_; }

  /**
   * @brief Converts one input report (including the report id byte when the descriptor uses ids)
   * into events. Returns the number of events written to `out`.
   */
  int decode(const uint8_t* report, size_t len, HIDEvent* out, int maxOut, uint8_t device = 0) const {
    if (boot_ == AppKind::Keyboard) return decodeBootKeyboard(report, len, out, maxOut, device);
    if (boot_ == AppKind::Mouse) return decodeBootMouse(report, len, out, maxOut, device);
    if (!parsed_ || len == 0) return 0;

    uint8_t id = 0;
    const uint8_t* data = report;
    size_t dataLen = len;
    if (usesReportIds_) {
      id = report[0];
      data++;
      dataLen--;
    }

    Acc acc;
    for (size_t f = 0; f < fieldCount_; f++) {
      const Field& fd = fields_[f];
      if (fd.reportId != id) continue;
      processField(fd, data, dataLen, acc);
    }
    return acc.emit(out, maxOut, device);
  }

  /// Decodes an 8 byte boot keyboard report.
  static int decodeBootKeyboard(const uint8_t* r, size_t len, HIDEvent* out, int maxOut, uint8_t device = 0) {
    if (len < 3 || maxOut < 1) return 0;
    uint8_t keys[6] = {0};
    for (size_t i = 0; i < 6 && i + 2 < len; i++) keys[i] = r[i + 2];
    if (keys[0] == 0x01) return 0;  // rollover error: keep previous state
    out[0] = HIDEvent::makeKeyboard(r[0], keys, device);
    return 1;
  }

  /// Decodes a boot mouse report: buttons, X, Y [, wheel].
  static int decodeBootMouse(const uint8_t* r, size_t len, HIDEvent* out, int maxOut, uint8_t device = 0) {
    if (len < 3 || maxOut < 1) return 0;
    out[0] = HIDEvent::makeMouse(r[0], (int8_t)r[1], (int8_t)r[2], len > 3 ? (int8_t)r[3] : 0, 0, device);
    return 1;
  }

  /// Scales `v` from logical min..max to -32767..32767.
  static int16_t scaleAxis(int32_t v, int32_t min, int32_t max) {
    if (max <= min) return 0;
    if (v < min) v = min;
    if (v > max) v = max;
    int64_t r = ((int64_t)(v - min) * 65534) / (int64_t)(max - min) - 32767;
    return (int16_t)r;
  }
  /// Scales `v` from logical min..max to 0..32767.
  static int16_t scalePosition(int32_t v, int32_t min, int32_t max) {
    if (max <= min) return 0;
    if (v < min) v = min;
    if (v > max) v = max;
    return (int16_t)(((int64_t)(v - min) * 32767) / (int64_t)(max - min));
  }

 private:
  /// Global items of the report descriptor (kept across main items, saved by Push/Pop).
  struct Global {
    uint16_t usagePage = 0;
    int32_t logMin = 0;
    int32_t logMax = 0;
    uint32_t logMinUnsigned = 0;
    uint32_t logMaxUnsigned = 0;
    uint8_t reportSize = 0;
    uint16_t reportCount = 0;
    uint8_t reportId = 0;
  };
  /// Local items of the report descriptor (reset after each main item).
  struct Local {
    uint32_t usages[THID_PARSER_MAX_USAGES];
    uint8_t count = 0;
    uint32_t min = 0;
    uint32_t max = 0;
    bool hasMin = false;
    bool hasMax = false;
  };
  /// One Input/Output main item: its position in the report and how to decode it.
  struct Field {
    uint8_t reportId;
    AppKind app;
    uint8_t bitSize;
    uint8_t flags;  // bit1 variable, bit2 relative, bit6 null state
    uint16_t count;
    uint16_t bitOffset;
    int32_t logMin;
    int32_t logMax;
    uint32_t usageMin;  // page << 16 | usage
    uint32_t usageMax;
    uint16_t usageStart;  // explicit usages in pool_
    uint8_t usageCount;

    /// True for Variable items, false for Array items.
    bool isVariable() const { return flags & 0x02; }
    /// True for relative values (e.g. mouse moves).
    bool isRelative() const { return flags & 0x04; }
    /// Usage of element `i` (page << 16 | usage).
    uint32_t usageAt(const uint32_t* pool, uint16_t i) const {
      if (usageCount > 0) return pool[usageStart + (i < usageCount ? i : usageCount - 1)];
      uint32_t u = usageMin + i;
      return u > usageMax ? usageMax : u;
    }
  };

  /// Accumulates the values of one report per application kind.
  struct Acc {
    bool hasKeyboard = false, hasMouse = false, hasGamepad = false, hasConsumer = false;
    bool rollover = false;
    KeyboardData kb{};
    int keyCount = 0;
    MouseData mouse{};
    GamepadData pad{};
    uint16_t consumer = 0;

    /// Creates an empty state (hat centered).
    Acc() { pad.hat = kHatCentered; }

    /// Adds a pressed key (modifiers go to the modifier byte).
    void addKey(uint8_t k) {
      if (k == 0) return;
      if (k <= 3) {  // ErrorRollOver, POSTFail, ErrorUndefined
        rollover = true;
        return;
      }
      if (k >= 0xE0 && k <= 0xE7) {
        kb.modifiers |= (uint8_t)(1u << (k - 0xE0));
        return;
      }
      for (int i = 0; i < keyCount; i++)
        if (kb.keys[i] == k) return;
      if (keyCount < 6) kb.keys[keyCount++] = k;
    }

    /// Writes the collected events to `out`; returns their number.
    int emit(HIDEvent* out, int maxOut, uint8_t device) const {
      int n = 0;
      if (hasKeyboard && !rollover && n < maxOut) out[n++] = HIDEvent::makeKeyboard(kb.modifiers, kb.keys, device);
      if (hasMouse && n < maxOut) {
        HIDEvent e = HIDEvent::makeMouse(mouse.buttons, mouse.x, mouse.y, mouse.wheel, mouse.pan, device);
        e.mouse.absolute = mouse.absolute;
        out[n++] = e;
      }
      if (hasConsumer && n < maxOut) out[n++] = HIDEvent::makeConsumer(consumer, device);
      if (hasGamepad && n < maxOut) out[n++] = HIDEvent::makeGamepad(pad.axes, pad.hat, pad.buttons, device);
      return n;
    }
  };

  Field fields_[THID_PARSER_MAX_FIELDS];
  size_t fieldCount_ = 0;
  uint32_t pool_[THID_PARSER_MAX_FIELDS * 2];
  uint16_t poolUsed_ = 0;
  uint8_t ids_[16];
  uint16_t idBits_[16];
  uint8_t idCount_ = 0;
  bool usesReportIds_ = false;
  bool parsed_ = false;
  AppKind boot_ = AppKind::None;
  uint8_t kinds_ = 0;

  static AppKind classify(const Local& l, uint16_t page) {
    uint32_t u = l.count > 0 ? l.usages[0] : (l.hasMin ? l.min : 0);
    if ((u >> 16) == 0) u |= (uint32_t)page << 16;
    uint16_t p = (uint16_t)(u >> 16), id = (uint16_t)(u & 0xFFFF);
    if (p == hidusage::PageGenericDesktop) {
      if (id == hidusage::Keyboard || id == hidusage::Keypad) return AppKind::Keyboard;
      if (id == hidusage::Mouse || id == hidusage::Pointer) return AppKind::Mouse;
      if (id == hidusage::Joystick || id == hidusage::GamePad || id == hidusage::MultiAxis) return AppKind::Gamepad;
    }
    if (p == hidusage::PageConsumer && id == hidusage::ConsumerControl) return AppKind::Consumer;
    return AppKind::Other;
  }

  uint16_t& bitsFor(uint8_t id) {
    for (uint8_t i = 0; i < idCount_; i++)
      if (ids_[i] == id) return idBits_[i];
    if (idCount_ < 16) {
      ids_[idCount_] = id;
      idBits_[idCount_] = 0;
      return idBits_[idCount_++];
    }
    static uint16_t overflow;
    overflow = 0;
    return overflow;
  }

  void addInput(const Global& g, const Local& l, uint8_t flags, AppKind app) {
    uint16_t& bits = bitsFor(g.reportId);
    uint32_t total = (uint32_t)g.reportSize * g.reportCount;
    uint16_t offset = bits;
    bits = (uint16_t)(bits + total);
    bool constant = flags & 0x01;
    if (constant || total == 0 || g.reportSize > 32) return;
    if (app == AppKind::None || app == AppKind::Other) return;
    if (fieldCount_ >= THID_PARSER_MAX_FIELDS) return;

    Field& f = fields_[fieldCount_];
    f.reportId = g.reportId;
    f.app = app;
    f.bitSize = g.reportSize;
    f.flags = flags;
    f.count = g.reportCount;
    f.bitOffset = offset;
    f.logMin = g.logMin;
    f.logMax = g.logMax;
    // common descriptor bug: Logical Maximum 0xFF meant as 255 with minimum 0
    if (f.logMin >= 0 && f.logMax < f.logMin) f.logMax = (int32_t)g.logMaxUnsigned;
    auto complete = [&](uint32_t u) { return (u >> 16) == 0 ? (u | ((uint32_t)g.usagePage << 16)) : u; };
    f.usageMin = complete(l.hasMin ? l.min : 0);
    f.usageMax = complete(l.hasMax ? l.max : (l.hasMin ? l.min : 0));
    f.usageCount = 0;
    f.usageStart = poolUsed_;
    if (l.count > 0 && !l.hasMin) {
      for (uint8_t i = 0; i < l.count && poolUsed_ < sizeof(pool_) / sizeof(pool_[0]); i++) {
        pool_[poolUsed_++] = complete(l.usages[i]);
        f.usageCount++;
      }
    }
    if (f.usageCount == 0 && !l.hasMin) return;  // no usage at all
    fieldCount_++;
    switch (app) {
      case AppKind::Keyboard: kinds_ |= KindKeyboard; break;
      case AppKind::Mouse: kinds_ |= KindMouse; break;
      case AppKind::Gamepad: kinds_ |= KindGamepad; break;
      case AppKind::Consumer: kinds_ |= KindConsumer; break;
      default: break;
    }
  }

  static bool extract(const uint8_t* data, size_t len, uint32_t bitOffset, uint8_t bitSize, uint32_t& out) {
    if (bitOffset + bitSize > len * 8) return false;
    uint32_t v = 0;
    for (uint8_t b = 0; b < bitSize; b++) {
      uint32_t pos = bitOffset + b;
      if (data[pos >> 3] & (1u << (pos & 7))) v |= (1u << b);
    }
    out = v;
    return true;
  }

  void processField(const Field& f, const uint8_t* data, size_t len, Acc& acc) const {
    // a report containing the collection also reports "nothing pressed"
    if (f.app == AppKind::Keyboard && ((f.usageMin >> 16) == hidusage::PageKeyboard ||
                                       (f.usageCount && (pool_[f.usageStart] >> 16) == hidusage::PageKeyboard)))
      acc.hasKeyboard = true;
    if (f.app == AppKind::Consumer) acc.hasConsumer = true;
    for (uint16_t i = 0; i < f.count; i++) {
      uint32_t raw;
      if (!extract(data, len, (uint32_t)f.bitOffset + (uint32_t)i * f.bitSize, f.bitSize, raw)) return;
      int32_t v = (int32_t)raw;
      if (f.logMin < 0 && f.bitSize < 32 && (raw & (1u << (f.bitSize - 1)))) v = (int32_t)(raw | (~0u << f.bitSize));

      if (!f.isVariable()) {  // array: value selects a usage
        if (v < f.logMin || v > f.logMax) continue;
        uint32_t u = f.usageAt(pool_, (uint16_t)(v - f.logMin));
        arrayUsage(f, u, acc);
        continue;
      }
      uint32_t u = f.usageAt(pool_, i);
      variableUsage(f, u, v, acc);
    }
  }

  static void arrayUsage(const Field& f, uint32_t u, Acc& acc) {
    uint16_t page = (uint16_t)(u >> 16), id = (uint16_t)(u & 0xFFFF);
    if (page == hidusage::PageKeyboard) {
      acc.hasKeyboard = true;
      acc.addKey((uint8_t)id);
    } else if (page == hidusage::PageConsumer) {
      acc.hasConsumer = true;
      if (id && !acc.consumer) acc.consumer = id;
    } else if (page == hidusage::PageButton) {
      setButton(f.app, id, 1, acc);
    }
  }

  static void setButton(AppKind app, uint16_t id, int32_t v, Acc& acc) {
    if (app == AppKind::Mouse) {
      acc.hasMouse = true;
      if (v && id >= 1 && id <= 8) acc.mouse.buttons |= (uint8_t)(1u << (id - 1));
    } else if (app == AppKind::Gamepad) {
      acc.hasGamepad = true;
      if (v && id >= 1 && id <= 32) acc.pad.buttons |= (1u << (id - 1));
    }
  }

  static void variableUsage(const Field& f, uint32_t u, int32_t v, Acc& acc) {
    uint16_t page = (uint16_t)(u >> 16), id = (uint16_t)(u & 0xFFFF);
    switch (page) {
      case hidusage::PageKeyboard:
        acc.hasKeyboard = true;
        if (v) acc.addKey((uint8_t)id);
        return;
      case hidusage::PageButton:
        setButton(f.app, id, v, acc);
        return;
      case hidusage::PageConsumer:
        if (f.app == AppKind::Mouse && id == hidusage::ACPan) {
          acc.hasMouse = true;
          acc.mouse.pan = clamp16(v);
          return;
        }
        if (f.app == AppKind::Consumer || f.app == AppKind::Keyboard) {
          acc.hasConsumer = true;
          if (v && !acc.consumer) acc.consumer = id;
        }
        return;
      case hidusage::PageGenericDesktop:
        break;
      default:
        return;
    }
    // generic desktop
    if (f.app == AppKind::Mouse) {
      acc.hasMouse = true;
      if (id == hidusage::X || id == hidusage::Y) {
        int16_t val;
        if (f.isRelative()) {
          val = clamp16(v);
        } else {
          acc.mouse.absolute = 1;
          val = scalePosition(v, f.logMin, f.logMax);
        }
        if (id == hidusage::X) acc.mouse.x = val;
        else acc.mouse.y = val;
      } else if (id == hidusage::Wheel) {
        acc.mouse.wheel = clamp16(v);
      }
    } else if (f.app == AppKind::Gamepad) {
      acc.hasGamepad = true;
      if (id >= hidusage::X && id <= hidusage::Rz) {
        acc.pad.axes[id - hidusage::X] = scaleAxis(v, f.logMin, f.logMax);
      } else if (id == hidusage::HatSwitch) {
        int32_t positions = f.logMax - f.logMin + 1;
        if (v < f.logMin || v > f.logMax) {
          acc.pad.hat = kHatCentered;
        } else if (positions == 4) {
          acc.pad.hat = (uint8_t)((v - f.logMin) * 2);
        } else {
          acc.pad.hat = (uint8_t)((v - f.logMin) & 7);
        }
      }
    }
  }

  static int16_t clamp16(int32_t v) { return (int16_t)(v > 32767 ? 32767 : (v < -32767 ? -32767 : v)); }
};

}  // namespace thid
