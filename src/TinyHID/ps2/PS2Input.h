#pragma once
/**
 * @file PS2Input.h
 * @brief Common part of PS2KeyboardInput and PS2MouseInput: commands, connect and disconnect.
 */
#include "../core/HIDInput.h"
#include "../core/Logger.h"
#include "PS2Protocol.h"
#if defined(ARDUINO)
#include "PS2Port.h"
#endif

#ifndef THID_PS2_RETRY_MS
/// Interval for connect attempts while no device answers.
#define THID_PS2_RETRY_MS 2000
#endif

#ifndef THID_PS2_PING_MS
/// A device that sent nothing for this time is checked with a harmless command (0: never).
#define THID_PS2_PING_MS 2000
#endif

namespace thid {

/**
 * @brief Base of the PS/2 inputs: owns or uses a PS2Link and keeps the device connected.
 *
 * PS/2 has no hot plug detection: a device counts as connected after it answered the
 * initialization, and as removed when it no longer answers the check that is sent after
 * THID_PS2_PING_MS without data. A device that is plugged in again sends its self test
 * result (0xAA) and is initialized again.
 */
class PS2Input : public HIDInput {
 public:
#if defined(ARDUINO)
  /// Uses a PS2Port on the given GPIOs.
  PS2Input(uint8_t clockPin, uint8_t dataPin) : port_(clockPin, dataPin), link_(&port_) {}
#endif
  /// Uses an existing link (e.g. a simulated device in tests).
  explicit PS2Input(PS2Link& link)
      :
#if defined(ARDUINO)
        port_(255, 255),
#endif
        link_(&link) {
  }

  /// Starts the link and initializes the device if one is connected.
  bool begin() override {
    if (!link_->begin()) {
      THID_LOGGER.error("%s: link start failed", name());
      return false;
    }
    connect();
    return true;
  }

  /// Reads the device; reconnects or detects its removal.
  void loop() override {
    uint32_t now = millis();
    if (!connected_) {
      if (now - lastTry_ >= THID_PS2_RETRY_MS) connect();
      return;
    }
    int budget = 64;
    int c;
    while (budget-- > 0 && (c = link_->read()) >= 0) {
      lastData_ = millis();
      onByte((uint8_t)c);
    }
    if (reinit_) {
      reinit_ = false;
      THID_LOGGER.info("%s: device reset, initializing again", name());
      if (!initDevice()) disconnected();
      return;
    }
    if (pingMs_ && millis() - lastData_ >= pingMs_) {
      lastData_ = millis();
      if (!ping()) disconnected();
    }
    if (connected_) idle();
  }

  /// True while a device answers.
  bool isConnected() const override { return connected_; }

  /// Interval of the check for a removed device (0: never; default THID_PS2_PING_MS).
  void setPingInterval(uint32_t ms) { pingMs_ = ms; }

 protected:
#if defined(ARDUINO)
  PS2Port port_;
#endif
  PS2Link* link_;
  bool reinit_ = false;  ///< set by onByte() when the device sent its self test result

  /// Resets and configures the device; returns false if it does not answer.
  virtual bool initDevice() = 0;
  /// Handles one byte that the device sent on its own (scan codes, packets).
  virtual void onByte(uint8_t b) = 0;
  /// Checks that the device still answers.
  virtual bool ping() = 0;
  /// Called in loop() while connected, after the received bytes are handled.
  virtual void idle() {}
  /// DeviceAdded event for the connected device.
  virtual HIDEvent addedEvent() const = 0;

  /// Returns the next byte from the device, waiting at most `timeoutMs`; -1 on timeout.
  int readByte(uint32_t timeoutMs) {
    uint32_t start = millis();
    while (true) {
      int c = link_->read();
      if (c >= 0) return c;
      if (millis() - start >= timeoutMs) return -1;
      yield();
    }
  }

  /// Sends a command byte and waits for the acknowledge (resent up to 2 times on 0xFE).
  /// Other bytes received meanwhile go to onByte() unless `quiet` is set.
  bool command(uint8_t b, bool quiet = false) {
    for (int attempt = 0; attempt < 3; attempt++) {
      if (!link_->write(b)) return false;
      while (true) {
        int r = readByte(25);
        if (r < 0) return false;
        if (r == ps2::Ack) return true;
        if (r == ps2::Resend) break;
        if (!quiet) onByte((uint8_t)r);
      }
    }
    return false;
  }

  /// Sends the reset command and waits for the self test result (0xAA).
  bool resetDevice() {
    link_->clear();
    if (!command(ps2::CmdReset, true)) return false;
    while (true) {
      int r = readByte(1000);
      if (r < 0) return false;
      if (r == ps2::BatOk) return true;
      if (r == ps2::BatFail1 || r == ps2::BatFail2) {
        THID_LOGGER.error("%s: device self test failed", name());
        return false;
      }
    }
  }

 private:
  bool connected_ = false;
  uint32_t lastTry_ = 0, lastData_ = 0;
  uint32_t pingMs_ = THID_PS2_PING_MS;

  void connect() {
    lastTry_ = millis();
    if (!initDevice()) return;
    connected_ = true;
    lastData_ = millis();
    THID_LOGGER.info("%s: device connected", name());
    emit(addedEvent());
  }

  void disconnected() {
    connected_ = false;
    lastTry_ = millis();
    THID_LOGGER.info("%s: device removed", name());
    emit(HIDEvent::makeDeviceRemoved(0));
  }
};

}  // namespace thid
