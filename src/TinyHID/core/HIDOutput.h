#pragma once
/**
 * @file HIDOutput.h
 * @brief Base class of all event destinations.
 */
#include "HIDEvent.h"

namespace thid {

/**
 * @brief Destination of HID events (USB device, BLE peripheral, Stream, uinput ...).
 *
 * write() is only called from HIDBridge::loop(), never concurrently.
 */
class HIDOutput {
 public:
  virtual ~HIDOutput() = default;

  /// Starts the output; returns false if it could not be started.
  virtual bool begin() = 0;
  /// Stops the output.
  virtual void end() {}
  /// Called from HIDBridge::loop().
  virtual void loop() {}
  /// True when the host/peer is connected and reports can be sent.
  virtual bool isConnected() const { return true; }
  /// Short name used in log messages.
  virtual const char* name() const = 0;

  /// True if events of this type are handled; others are not passed to write().
  virtual bool supports(EventType type) const { return (supportedMask() & eventMask(type)) != 0; }
  /// Mask of the supported event types (see eventMask()).
  virtual uint16_t supportedMask() const { return kNormalizedEvents; }

  /// Handles one event; returns false if it could not be sent.
  virtual bool write(const HIDEvent& event) = 0;
};

}  // namespace thid
