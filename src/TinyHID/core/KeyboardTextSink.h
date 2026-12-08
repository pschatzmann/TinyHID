#pragma once
/**
 * @file KeyboardTextSink.h
 * @brief Output that turns keyboard events into text lines (barcode scanners, keyboards).
 */
#include "HIDOutput.h"

namespace thid {

/// HID key usage (page 0x07) to ASCII, US layout: {unshifted, shifted}; 0 = no character.
inline void hidUsageToAscii(uint8_t usage, bool shift, char& out) {
  static const char normal[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\x1b\b\t -=[]\\#;'`,./";
  static const char shifted[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\x1b\b\t _+{}|~:\"~<>?";
  out = 0;
  if (usage >= 0x04 && usage <= 0x38) {
    out = shift ? shifted[usage - 0x04] : normal[usage - 0x04];
  } else if (usage >= 0x54 && usage <= 0x63) {  // keypad
    static const char keypad[] = "/*-+\n1234567890.";
    out = keypad[usage - 0x54];
  }
}

/**
 * @brief Collects the characters typed on keyboards and calls a callback for each line.
 *
 * Typical use: barcode scanners, which type the code followed by Enter.
 * Each device has its own line buffer. Only newly pressed keys produce characters.
 * Layout: US (setTranslator() installs another one).
 */
class KeyboardTextSink : public HIDOutput {
 public:
  /// Called with a complete line (without the line end) and the device key (source << 8 | device).
  typedef void (*LineCallback)(const char* line, uint16_t device, void* ref);
  /// Translates a key usage with shift state to a character (0 = none).
  typedef char (*Translator)(uint8_t usage, bool shift);

  /// Calls `cb` with every completed line; `ref` is passed to it unchanged.
  explicit KeyboardTextSink(LineCallback cb = nullptr, void* ref = nullptr) : cb_(cb), ref_(ref) {}

  /// Replaces the line callback and its context pointer.
  void setCallback(LineCallback cb, void* ref = nullptr) {
    cb_ = cb;
    ref_ = ref;
  }
  /// Replaces the translation of key codes to characters (keyboard layout).
  void setTranslator(Translator t) { translator_ = t; }
  /// Optional Print every typed character is echoed to.
  void setEcho(Print* p) { echo_ = p; }

  /// Nothing to start: always true.
  bool begin() override { return true; }
  /// Returns "text".
  const char* name() const override { return "text"; }
  /// Keyboard and release events.
  uint16_t supportedMask() const override {
    return eventMask(EventType::Keyboard) | eventMask(EventType::DeviceRemoved) | eventMask(EventType::ReleaseAll);
  }

  /// Adds the newly pressed keys to the device's line; Enter completes it.
  bool write(const HIDEvent& e) override {
    if (e.type != EventType::Keyboard) {
      for (auto& s : slots_)
        if (s.used && (e.type == EventType::ReleaseAll ? (s.key >> 8) == e.source : s.key == e.deviceKey()))
          memset(s.prev, 0, sizeof(s.prev));
      return true;
    }
    Slot& s = slot(e.deviceKey());
    bool shift = e.keyboard.modifiers & (ModLeftShift | ModRightShift);
    for (uint8_t k : e.keyboard.keys) {
      if (k == 0 || memchr(s.prev, k, sizeof(s.prev))) continue;  // not newly pressed
      char c = translator_ ? translator_(k, shift) : 0;
      if (!translator_) hidUsageToAscii(k, shift, c);
      if (c) addChar(s, c);
    }
    memcpy(s.prev, e.keyboard.keys, sizeof(s.prev));
    return true;
  }

 private:
  /// Line buffer and previous key state of one keyboard.
  struct Slot {
    bool used = false;
    uint16_t key = 0;
    uint8_t prev[6] = {0};
    char line[128];
    size_t len = 0;
  };
  Slot slots_[4];
  uint8_t next_ = 0;
  LineCallback cb_;
  void* ref_;
  Translator translator_ = nullptr;
  Print* echo_ = nullptr;

  Slot& slot(uint16_t key) {
    for (auto& s : slots_)
      if (s.used && s.key == key) return s;
    for (auto& s : slots_)
      if (!s.used) {
        s = Slot();
        s.used = true;
        s.key = key;
        return s;
      }
    Slot& s = slots_[next_++ % 4];  // reuse the oldest
    s = Slot();
    s.used = true;
    s.key = key;
    return s;
  }

  void addChar(Slot& s, char c) {
    if (echo_) echo_->write((uint8_t)c);
    if (c == '\n' || c == '\r') {
      s.line[s.len] = 0;
      if (cb_) cb_(s.line, s.key, ref_);
      s.len = 0;
      return;
    }
    if (c == '\b') {
      if (s.len) s.len--;
      return;
    }
    if ((uint8_t)c < 0x20 && c != '\t') return;
    if (s.len < sizeof(s.line) - 1) s.line[s.len++] = c;
  }
};

}  // namespace thid
