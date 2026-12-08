#pragma once
/**
 * @file HIDBridge.h
 * @brief Connects inputs with outputs.
 */
#include "EventQueue.h"
#include "HIDInput.h"
#include "HIDOutput.h"
#include "Logger.h"

namespace thid {

/**
 * @brief Collects events of all inputs in a queue and passes them to the outputs.
 *
 * By default every input is routed to every output (each output only gets the event
 * types it supports). After the first call of route() only the explicit routes are used.
 *
 * @code
 * HIDBridge bridge;
 * bridge.addInput(bleKeyboard);
 * bridge.addOutput(usbDevice);
 * bridge.begin();
 * void loop() { bridge.loop(); }
 * @endcode
 */
class HIDBridge : public HIDEventSink {
 public:
  /// Creates a bridge that routes every input to every output.
  HIDBridge() { setDefaultRoutes(); }

  /// Adds an input; returns its id (used in route()) or -1 if there is no space.
  int addInput(HIDInput& in) {
    if (inputCount_ >= THID_MAX_INPUTS) return -1;
    in.setSink(this, (uint8_t)inputCount_);
    inputs_[inputCount_] = &in;
    return inputCount_++;
  }

  /// Adds an output; returns its id (used in route()) or -1 if there is no space.
  int addOutput(HIDOutput& out) {
    if (outputCount_ >= THID_MAX_OUTPUTS) return -1;
    outputs_[outputCount_] = &out;
    return outputCount_++;
  }

  /// Routes events of the types in `typeMask` from input `in` to output `out`.
  /// The first call removes the default all-to-all routing.
  bool route(int in, int out, uint16_t typeMask = kAllEvents) {
    if (in < 0 || in >= THID_MAX_INPUTS || out < 0 || out >= THID_MAX_OUTPUTS) return false;
    if (defaultRoutes_) {
      memset(routes_, 0, sizeof(routes_));
      defaultRoutes_ = false;
    }
    routes_[in][out] = typeMask;
    return true;
  }
  /// Routes events from `in` to `out` (by object).
  bool route(HIDInput& in, HIDOutput& out, uint16_t typeMask = kAllEvents) {
    return route(indexOf(in), indexOf(out), typeMask);
  }
  /// Removes the route from `in` to `out`.
  bool unroute(int in, int out) { return route(in, out, 0); }

  /// Back to routing every input to every output.
  void setDefaultRoutes() {
    for (auto& row : routes_)
      for (auto& m : row) m = kAllEvents;
    defaultRoutes_ = true;
  }

  /// Starts all outputs, then all inputs. Returns false if one of them failed (all are started anyway).
  bool begin() {
    bool ok = true;
    for (int i = 0; i < outputCount_; i++) {
      if (!outputs_[i]->begin()) {
        THID_LOGGER.error("output %s: begin failed", outputs_[i]->name());
        ok = false;
      }
    }
    for (int i = 0; i < inputCount_; i++) {
      if (!inputs_[i]->begin()) {
        THID_LOGGER.error("input %s: begin failed", inputs_[i]->name());
        ok = false;
      }
    }
    return ok;
  }

  /// Stops all inputs and outputs.
  void end() {
    for (int i = 0; i < inputCount_; i++) inputs_[i]->end();
    for (int i = 0; i < outputCount_; i++) outputs_[i]->end();
    queue_.clear();
  }

  /// Polls inputs and outputs and dispatches the queued events. Call it often from loop().
  void loop() {
    for (int i = 0; i < inputCount_; i++) inputs_[i]->loop();
    dispatchQueued();
    for (int i = 0; i < outputCount_; i++) outputs_[i]->loop();
  }

  /// Dispatches all queued events to the outputs (part of loop()).
  void dispatchQueued() {
    HIDEvent e;
    while (queue_.pop(e)) dispatch(e);
    uint32_t d = queue_.dropped();
    if (d != reportedDrops_) {
      THID_LOGGER.warning("queue full: %lu events dropped", (unsigned long)(d - reportedDrops_));
      reportedDrops_ = d;
    }
  }

  /// Called by the inputs: queues the event (thread safe, no logging: may run in a callback/IRQ).
  void onEvent(const HIDEvent& event) override { queue_.push(event); }

  /// Passes an event directly to the routed outputs (no queue; call only from the loop task).
  void dispatch(const HIDEvent& e) {
    if (e.source >= THID_MAX_INPUTS) return;
    if (THID_LOGGER.enabled(Logger::LogLevel::Debug))
      THID_LOGGER.debug("in %u dev %u: %s", e.source, e.device, toString(e.type));
    for (int o = 0; o < outputCount_; o++) {
      if ((routes_[e.source][o] & eventMask(e.type)) == 0) continue;
      HIDOutput* out = outputs_[o];
      if (!out->supports(e.type)) continue;
      if (!out->write(e)) {
        THID_LOGGER.debug("output %s: %s not sent", out->name(), toString(e.type));
      }
    }
  }

  /// Number of added inputs.
  int inputCount() const { return inputCount_; }
  /// Number of added outputs.
  int outputCount() const { return outputCount_; }
  /// Returns input `i` (the index returned by addInput()), or nullptr.
  HIDInput* input(int i) { return i >= 0 && i < inputCount_ ? inputs_[i] : nullptr; }
  /// Returns output `i` (the index returned by addOutput()), or nullptr.
  HIDOutput* output(int i) { return i >= 0 && i < outputCount_ ? outputs_[i] : nullptr; }
  /// Events dropped because the queue was full.
  uint32_t droppedEvents() const { return queue_.dropped(); }

 private:
  HIDInput* inputs_[THID_MAX_INPUTS] = {};
  HIDOutput* outputs_[THID_MAX_OUTPUTS] = {};
  int inputCount_ = 0;
  int outputCount_ = 0;
  uint16_t routes_[THID_MAX_INPUTS][THID_MAX_OUTPUTS];
  bool defaultRoutes_ = true;
  EventQueue<THID_QUEUE_SIZE> queue_;
  uint32_t reportedDrops_ = 0;

  int indexOf(HIDInput& in) {
    for (int i = 0; i < inputCount_; i++)
      if (inputs_[i] == &in) return i;
    return -1;
  }
  int indexOf(HIDOutput& out) {
    for (int i = 0; i < outputCount_; i++)
      if (outputs_[i] == &out) return i;
    return -1;
  }
};

}  // namespace thid
