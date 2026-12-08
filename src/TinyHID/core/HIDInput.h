#pragma once
/**
 * @file HIDInput.h
 * @brief Base class of all event sources (BLE, Bluetooth, USB, Stream, CH9350, Linux ...).
 */
#include "HIDEvent.h"

namespace thid {

/**
 * @brief Source of HID events.
 *
 * A subclass calls emit() for every event. emit() may be called from any task,
 * core or callback: the HIDBridge queues the event and dispatches it in its loop().
 */
class HIDInput {
 public:
  virtual ~HIDInput() = default;

  /// Starts the input; returns false if it could not be started.
  virtual bool begin() = 0;
  /// Stops the input.
  virtual void end() {}
  /// Called from HIDBridge::loop(): poll devices here if needed.
  virtual void loop() {}
  /// True while at least one device (or the peer) is connected.
  virtual bool isConnected() const { return true; }
  /// Short name for logging.
  virtual const char* name() const = 0;

  /// Connects the input to a sink (done by HIDBridge::addInput()); `id` becomes HIDEvent::source.
  void setSink(HIDEventSink* sink, uint8_t id) {
    sink_ = sink;
    id_ = id;
  }
  /// Index of this input in the bridge.
  uint8_t id() const { return id_; }

 protected:
  /// Hands an event to the sink; `source` is set to the id of this input.
  void emit(HIDEvent event) {
    event.source = id_;
    HIDEventSink* s = sink_;
    if (s) s->onEvent(event);
  }

  /// Sends the descriptor of a device as Descriptor events (for raw passthrough).
  void emitDescriptor(const uint8_t* desc, size_t len, uint8_t device) {
    for (size_t off = 0; off < len; off += kDescriptorChunk) {
      HIDEvent e;
      e.type = EventType::Descriptor;
      e.device = device;
      e.descriptor.offset = (uint16_t)off;
      e.descriptor.total = (uint16_t)len;
      size_t n = len - off;
      if (n > kDescriptorChunk) n = kDescriptorChunk;
      e.descriptor.len = (uint8_t)n;
      memcpy(e.descriptor.data, desc + off, n);
      emit(e);
    }
  }

 private:
  HIDEventSink* sink_ = nullptr;
  uint8_t id_ = 0;
};

}  // namespace thid
