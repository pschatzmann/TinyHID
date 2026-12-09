#pragma once
/**
 * @file CallbackOutput.h
 * @brief Output that passes every event to a callback function.
 */
#include "HIDOutput.h"

namespace thid {

/**
 * @brief Calls a function for every event routed to it, so events can be processed in the
 * sketch without writing an HIDOutput subclass.
 *
 * The callback runs in HIDBridge::loop() (never in a BLE/USB callback). A lambda without
 * captures can be used; pass state through the `ctx` pointer:
 * @code
 * CallbackOutput handler([](const HIDEvent& e, void*) {
 *   if (e.type == EventType::Keyboard) Serial.println(e.keyboard.keys[0], HEX);
 * });
 * bridge.addOutput(handler);
 * @endcode
 */
class CallbackOutput : public HIDOutput {
 public:
  using Callback = void (*)(const HIDEvent& event, void* ctx);

  /// Calls `cb` for every event routed to this output.
  /// @param cb function called with each event
  /// @param ctx pointer passed to `cb` unchanged
  /// @param mask event types passed to the callback (default all, see eventMask())
  /// @param name name used in log messages
  explicit CallbackOutput(Callback cb = nullptr, void* ctx = nullptr, uint16_t mask = kAllEvents,
                          const char* name = "callback")
      : cb_(cb), ctx_(ctx), mask_(mask), name_(name) {}

  /// Replaces the callback and its context pointer.
  void setCallback(Callback cb, void* ctx = nullptr) {
    cb_ = cb;
    ctx_ = ctx;
  }
  /// Selects the event types passed to the callback (eventMask() bits).
  void setMask(uint16_t mask) { mask_ = mask; }

  /// Nothing to start: always true.
  bool begin() override { return true; }
  /// Returns the name given in the constructor.
  const char* name() const override { return name_; }
  /// Returns the mask set in the constructor or setMask().
  uint16_t supportedMask() const override { return mask_; }

  /// Calls the callback; returns false if none is set.
  bool write(const HIDEvent& e) override {
    if (!cb_) return false;
    cb_(e, ctx_);
    return true;
  }

 private:
  Callback cb_;
  void* ctx_;
  uint16_t mask_;
  const char* name_;
};

}  // namespace thid
