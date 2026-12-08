#pragma once
/**
 * @file InputState.h
 * @brief Merges the keyboards, mouse buttons and consumer keys of several devices
 * into the state of one virtual device (used by outputs).
 */
#include "HIDEvent.h"

namespace thid {

/**
 * @brief State of all devices that send to one output.
 *
 * apply() takes every event; keyboard(), mouseButtons() and consumerUsage() then give
 * the merged state, e.g. two keyboards pressing keys at the same time give one report
 * with the keys of both. DeviceRemoved and ReleaseAll clear the state of the device/source.
 */
class InputState {
 public:
  /// Updates the state; returns true if the merged keyboard, button or consumer state changed.
  bool apply(const HIDEvent& e) {
    switch (e.type) {
      case EventType::Keyboard: {
        Slot* s = slot(e.deviceKey(), true);
        if (!s) return false;
        s->keyboard = e.keyboard;
        s->hasKeyboard = true;
        return recompute();
      }
      case EventType::Mouse: {
        Slot* s = slot(e.deviceKey(), true);
        if (!s) return false;
        s->buttons = e.mouse.buttons;
        return recompute();
      }
      case EventType::Consumer: {
        Slot* s = slot(e.deviceKey(), true);
        if (!s) return false;
        s->consumer = e.consumer.usage;
        return recompute();
      }
      case EventType::Gamepad: {
        Slot* s = slot(e.deviceKey(), true);
        if (s) s->gamepad = e.gamepad;
        return false;
      }
      case EventType::DeviceRemoved: {
        Slot* s = slot(e.deviceKey(), false);
        if (s) s->used = false;
        return recompute();
      }
      case EventType::ReleaseAll: {
        for (auto& s : slots_)
          if (s.used && (s.key >> 8) == e.source) s.used = false;
        return recompute();
      }
      default:
        return false;
    }
  }

  /// Clears everything.
  void reset() {
    for (auto& s : slots_) s.used = false;
    recompute();
  }

  /// Merged keyboard report (modifiers ORed, up to 6 keys of all keyboards).
  const KeyboardData& keyboard() const { return keyboard_; }
  /// Merged mouse buttons.
  uint8_t mouseButtons() const { return buttons_; }
  /// Consumer usage pressed last (0 = none).
  uint16_t consumerUsage() const { return consumer_; }
  /// True if any key, button or consumer key is pressed.
  bool anyPressed() const {
    if (keyboard_.modifiers || buttons_ || consumer_) return true;
    for (uint8_t k : keyboard_.keys)
      if (k) return true;
    return false;
  }

 private:
  /// Last known state of one source device.
  struct Slot {
    bool used = false;
    bool hasKeyboard = false;
    uint16_t key = 0;
    KeyboardData keyboard{};
    uint8_t buttons = 0;
    uint16_t consumer = 0;
    GamepadData gamepad{};
  };
  Slot slots_[THID_MAX_DEVICE_STATES];
  KeyboardData keyboard_{};
  uint8_t buttons_ = 0;
  uint16_t consumer_ = 0;

  Slot* slot(uint16_t key, bool create) {
    for (auto& s : slots_)
      if (s.used && s.key == key) return &s;
    if (!create) return nullptr;
    for (auto& s : slots_) {
      if (!s.used) {
        s = Slot();
        s.used = true;
        s.key = key;
        return &s;
      }
    }
    return nullptr;
  }

  bool recompute() {
    KeyboardData kb{};
    uint8_t buttons = 0;
    uint16_t consumer = 0;
    int n = 0;
    for (auto& s : slots_) {
      if (!s.used) continue;
      buttons |= s.buttons;
      if (s.consumer) consumer = s.consumer;
      if (!s.hasKeyboard) continue;
      kb.modifiers |= s.keyboard.modifiers;
      for (uint8_t k : s.keyboard.keys) {
        if (k == 0) continue;
        bool dup = false;
        for (int i = 0; i < n; i++) dup |= kb.keys[i] == k;
        if (!dup && n < 6) kb.keys[n++] = k;
      }
    }
    bool changed = memcmp(&kb, &keyboard_, sizeof(kb)) != 0 || buttons != buttons_ || consumer != consumer_;
    keyboard_ = kb;
    buttons_ = buttons;
    consumer_ = consumer;
    return changed;
  }
};

}  // namespace thid
