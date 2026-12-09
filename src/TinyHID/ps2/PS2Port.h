#pragma once
/**
 * @file PS2Port.h
 * @brief Host side of the PS/2 bit protocol on two GPIOs (clock and data), interrupt driven.
 */
#include "PS2Protocol.h"

#if defined(ARDUINO)

#if THID_PLATFORM_ESP32
#include "driver/gpio.h"
#endif

#ifndef THID_PS2_MAX_PORTS
/// Number of PS2Port objects that can be active at the same time.
#define THID_PS2_MAX_PORTS 4
#endif

#ifndef THID_PS2_RX_BUFFER
/// Received bytes buffered between the interrupt and loop().
#define THID_PS2_RX_BUFFER 32
#endif

#if defined(ARDUINO_ISR_ATTR)
#define THID_PS2_ISR ARDUINO_ISR_ATTR
#else
#define THID_PS2_ISR
#endif

namespace thid {

/**
 * @brief Connects a PS/2 keyboard or mouse to two GPIOs.
 *
 * Both lines are open collector: the port only pulls them low or releases them. They need
 * pull-up resistors (the internal ones are enabled, but 4.7k..10k external resistors are
 * more reliable). PS/2 devices run at 5 V: with 3.3 V boards (ESP32, RP2040) use a
 * bidirectional level shifter (e.g. a BSS138 module) on both lines.
 *
 * Bytes from the device are received in the clock interrupt and buffered; write() sends a
 * byte to the device and waits (at most about 20 ms) until the device has clocked it in.
 */
class PS2Port : public PS2Link {
 public:
  /// Port on the given GPIOs; the clock pin must support interrupts.
  PS2Port(uint8_t clockPin, uint8_t dataPin) : clock_(clockPin), data_(dataPin) {}
  ~PS2Port() override { end(); }

  /// Configures the pins and attaches the clock interrupt.
  bool begin() override {
    if (slot_ >= 0) return true;
    int slot = -1;
    for (int i = 0; i < THID_PS2_MAX_PORTS; i++)
      if (!ports()[i]) {
        slot = i;
        break;
      }
    if (slot < 0) return false;
    setupPin(clock_);
    setupPin(data_);
    bits_ = 0;
    head_ = 0;
    tail_ = 0;
    tx_ = TxIdle;
    ports()[slot] = this;
    slot_ = slot;
    attachInterrupt(digitalPinToInterrupt(clock_), isrFor(slot), FALLING);
    return true;
  }

  /// Detaches the interrupt and releases the lines.
  void end() {
    if (slot_ < 0) return;
    detachInterrupt(digitalPinToInterrupt(clock_));
    ports()[slot_] = nullptr;
    slot_ = -1;
  }

  /// Returns the next received byte, or -1.
  int read() override {
    if (head_ == tail_) return -1;
    uint8_t b = buf_[tail_];
    tail_ = (uint8_t)((tail_ + 1) % THID_PS2_RX_BUFFER);
    return b;
  }

  /// Sends one byte to the device; false if the device does not clock it in or acknowledge it.
  bool write(uint8_t b) override {
    if (slot_ < 0) return false;
    uint32_t t = micros();
    while (bits_ != 0 && micros() - t < 2000) {  // let a byte that is being received finish
    }
    pinLow(clock_);  // request to send: clock low for at least 100 us
    delayMicroseconds(120);
    txByte_ = b;
    txBit_ = 0;
    txOnes_ = 0;
    txAck_ = false;
    bits_ = 0;
    pinLow(data_);  // start bit
    tx_ = TxActive;
    pinRelease(clock_);  // the device now clocks the bits in
    uint32_t start = millis();
    while (tx_ == TxActive) {
      if (millis() - start > 20) {  // no device, or it did not finish
        tx_ = TxIdle;
        pinRelease(data_);
        bits_ = 0;
        return false;
      }
    }
    return txAck_;
  }

  /// Discards the received bytes that were not read yet.
  void clear() override { tail_ = head_; }

  /// Bytes that were dropped because of parity, framing or buffer overflow errors.
  uint32_t errors() const { return errors_; }

 private:
  enum : uint8_t { TxIdle = 0, TxActive = 1 };

  uint8_t clock_, data_;
  int slot_ = -1;
  volatile uint8_t bits_ = 0, shift_ = 0, ones_ = 0;
  volatile bool parityOk_ = false;
  volatile uint32_t lastUs_ = 0;
  volatile uint8_t buf_[THID_PS2_RX_BUFFER];
  volatile uint8_t head_ = 0, tail_ = 0;
  volatile uint8_t tx_ = TxIdle, txByte_ = 0, txBit_ = 0, txOnes_ = 0;
  volatile bool txAck_ = false;
  volatile uint32_t errors_ = 0;

  static void setupPin(uint8_t pin) {
#if defined(OUTPUT_OPEN_DRAIN) && defined(PULLUP)
    pinMode(pin, OUTPUT_OPEN_DRAIN | PULLUP);
    digitalWrite(pin, HIGH);
#else
    pinMode(pin, INPUT_PULLUP);
#endif
  }

  static THID_PS2_ISR int pinRead(uint8_t pin) {
#if THID_PLATFORM_ESP32
    return gpio_get_level((gpio_num_t)pin);
#else
    return digitalRead(pin);
#endif
  }

  static THID_PS2_ISR void pinLow(uint8_t pin) {
#if THID_PLATFORM_ESP32
    gpio_set_level((gpio_num_t)pin, 0);  // open drain: pulls low
#else
    digitalWrite(pin, LOW);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
#endif
  }

  static THID_PS2_ISR void pinRelease(uint8_t pin) {
#if THID_PLATFORM_ESP32
    gpio_set_level((gpio_num_t)pin, 1);  // open drain: released, pulled up
#else
    pinMode(pin, INPUT_PULLUP);
#endif
  }

  /// Called on every falling clock edge: the device has put the next bit on the data line.
  THID_PS2_ISR void onClock() {
    if (tx_ == TxActive) {
      sendBit();
      return;
    }
    uint32_t now = micros();
    if (bits_ != 0 && now - lastUs_ > 500) bits_ = 0;  // a bit takes 60..100 us: lost sync
    lastUs_ = now;
    int bit = pinRead(data_);
    if (bits_ == 0) {
      if (bit) return;  // not a start bit
      shift_ = 0;
      ones_ = 0;
      bits_ = 1;
    } else if (bits_ <= 8) {
      if (bit) {
        shift_ = (uint8_t)(shift_ | (1u << (bits_ - 1)));
        ones_ = (uint8_t)(ones_ + 1);
      }
      bits_ = (uint8_t)(bits_ + 1);
    } else if (bits_ == 9) {
      parityOk_ = ((ones_ + (bit ? 1 : 0)) & 1) == 1;  // odd parity
      bits_ = 10;
    } else {
      bits_ = 0;
      uint8_t next = (uint8_t)((head_ + 1) % THID_PS2_RX_BUFFER);
      if (!bit || !parityOk_ || next == tail_) {
        errors_ = errors_ + 1;
        return;
      }
      buf_[head_] = shift_;
      head_ = next;
    }
  }

  /// Host to device: puts the next bit on the data line while the clock is low.
  THID_PS2_ISR void sendBit() {
    uint8_t n = txBit_;
    if (n < 8) {
      bool one = (txByte_ >> n) & 1;
      if (one) {
        txOnes_ = (uint8_t)(txOnes_ + 1);
        pinRelease(data_);
      } else {
        pinLow(data_);
      }
    } else if (n == 8) {
      if ((txOnes_ & 1) == 0) pinRelease(data_);  // odd parity
      else pinLow(data_);
    } else if (n == 9) {
      pinRelease(data_);  // stop bit
    } else {
      txAck_ = pinRead(data_) == 0;  // the device pulls data low to acknowledge
      bits_ = 0;
      tx_ = TxIdle;
    }
    txBit_ = (uint8_t)(n + 1);
  }

  static THID_PS2_ISR PS2Port** ports() {
    static PS2Port* p[8] = {nullptr};  // isrFor() has 8 entries; begin() uses THID_PS2_MAX_PORTS
    return p;
  }

  template <int N>
  static THID_PS2_ISR void isr() {
    PS2Port* p = ports()[N];
    if (p) p->onClock();
  }

  static void (*isrFor(int slot))() {
    static void (*const table[])() = {isr<0>, isr<1>, isr<2>, isr<3>, isr<4>, isr<5>, isr<6>, isr<7>};
    static_assert(THID_PS2_MAX_PORTS <= 8, "THID_PS2_MAX_PORTS: at most 8");
    return table[slot];
  }
};

}  // namespace thid

#endif  // ARDUINO
