// PS/2: scan code set 2 decoding, mouse packets, keyboard and mouse initialization with simulated devices.
#include <thread>

#include "TestSupport.h"

/// Simulated PS/2 device: answers commands like a keyboard or mouse and queues the bytes it sends.
class FakeDevice : public PS2Link {
 public:
  enum Kind { Keyboard, Mouse };
  explicit FakeDevice(Kind k, uint8_t maxId = 4) : kind(k), maxId(maxId) {}

  Kind kind;
  uint8_t maxId;       // mouse: highest id it supports (0, 3, 4)
  bool present = true;  // false: unplugged, write() fails
  std::vector<uint8_t> written;
  std::vector<uint8_t> out;
  size_t pos = 0;

  bool begin() override { return true; }
  int read() override { return pos < out.size() ? out[pos++] : -1; }
  void clear() override { pos = out.size(); }
  void send(std::initializer_list<uint8_t> b) { out.insert(out.end(), b); }

  bool write(uint8_t b) override {
    if (!present) return false;
    written.push_back(b);
    if (arg_) {  // argument of the previous command
      if (lastCmd_ == ps2::CmdSetSampleRate) rates_.push_back(b);
      arg_ = false;
      send({ps2::Ack});
      return true;
    }
    lastCmd_ = b;
    switch (b) {
      case ps2::CmdReset:
        rates_.clear();
        id_ = 0;
        if (kind == Mouse) send({ps2::Ack, ps2::BatOk, 0x00});
        else send({ps2::Ack, ps2::BatOk});
        break;
      case ps2::CmdEcho: send({ps2::CmdEcho}); break;
      case ps2::CmdSetLeds:
      case ps2::CmdSetSampleRate:
        arg_ = true;
        send({ps2::Ack});
        break;
      case ps2::CmdGetId:
        updateId();
        send({ps2::Ack, id_});
        break;
      default: send({ps2::Ack});
    }
    return true;
  }

  std::vector<uint8_t> writtenSince(size_t n) const { return std::vector<uint8_t>(written.begin() + n, written.end()); }

 private:
  bool arg_ = false;
  uint8_t lastCmd_ = 0, id_ = 0;
  std::vector<uint8_t> rates_;

  void updateId() {
    size_t n = rates_.size();
    if (n >= 3) {
      uint8_t a = rates_[n - 3], b = rates_[n - 2], c = rates_[n - 1];
      if (a == 200 && b == 100 && c == 80 && maxId >= 3) id_ = 3;
      if (a == 200 && b == 200 && c == 80 && id_ == 3 && maxId >= 4) id_ = 4;
    }
  }
};

static std::vector<HIDEvent> decode(PS2KeyboardDecoder& d, std::initializer_list<uint8_t> bytes) {
  std::vector<HIDEvent> r;
  HIDEvent ev[2];
  for (uint8_t b : bytes) {
    int n = d.add(b, ev);
    for (int i = 0; i < n; i++) r.push_back(ev[i]);
  }
  return r;
}

TEST(keyboard_make_and_break) {
  PS2KeyboardDecoder d;
  auto e = decode(d, {0x1C});  // A
  CHECK_EQ(e.size(), 1);
  CHECK(e[0].type == EventType::Keyboard);
  CHECK_EQ(e[0].keyboard.keys[0], 0x04);
  e = decode(d, {0xF0, 0x1C});
  CHECK_EQ(e.size(), 1);
  CHECK_EQ(e[0].keyboard.keys[0], 0);
}

TEST(keyboard_modifiers_and_extended_keys) {
  PS2KeyboardDecoder d;
  auto e = decode(d, {0x12, 0xE0, 0x14, 0xE0, 0x75});  // left shift, right ctrl, up
  CHECK_EQ(e.size(), 3);
  CHECK_EQ(e[2].keyboard.modifiers, ModLeftShift | ModRightCtrl);
  CHECK_EQ(e[2].keyboard.keys[0], 0x52);
  e = decode(d, {0xE0, 0xF0, 0x75, 0xE0, 0xF0, 0x14, 0xF0, 0x12});
  CHECK_EQ(e.size(), 3);
  CHECK_EQ(e[2].keyboard.modifiers, 0);
  CHECK_EQ(e[2].keyboard.keys[0], 0);
  // keypad Enter and keypad / are extended, keypad 1 is not
  e = decode(d, {0xE0, 0x5A, 0xE0, 0x4A, 0x69});
  CHECK_EQ(e[2].keyboard.keys[0], 0x58);
  CHECK_EQ(e[2].keyboard.keys[1], 0x54);
  CHECK_EQ(e[2].keyboard.keys[2], 0x59);
}

TEST(keyboard_typematic_repeat) {
  PS2KeyboardDecoder d;
  auto e = decode(d, {0x1C, 0x1C, 0x1C, 0x12, 0x12});
  CHECK_EQ(e.size(), 2);  // A once, shift once
}

TEST(keyboard_print_screen_and_pause) {
  PS2KeyboardDecoder d;
  auto e = decode(d, {0xE0, 0x12, 0xE0, 0x7C});  // Print Screen with fake shift
  CHECK_EQ(e.size(), 1);
  CHECK_EQ(e[0].keyboard.modifiers, 0);
  CHECK_EQ(e[0].keyboard.keys[0], 0x46);
  e = decode(d, {0xE0, 0xF0, 0x7C, 0xE0, 0xF0, 0x12});
  CHECK_EQ(e.size(), 1);
  CHECK_EQ(e[0].keyboard.keys[0], 0);
  e = decode(d, {0xE1, 0x14, 0x77, 0xE1, 0xF0, 0x14, 0xF0, 0x77});  // Pause: press and release
  CHECK_EQ(e.size(), 2);
  CHECK_EQ(e[0].keyboard.keys[0], 0x48);
  CHECK_EQ(e[1].keyboard.keys[0], 0);
  CHECK(d.idle());
  e = decode(d, {0x1C});  // decoding continues normally
  CHECK_EQ(e[0].keyboard.keys[0], 0x04);
}

TEST(keyboard_multimedia_keys) {
  PS2KeyboardDecoder d;
  auto e = decode(d, {0xE0, 0x32, 0xE0, 0x32});  // volume up, repeated
  CHECK_EQ(e.size(), 1);
  CHECK(e[0].type == EventType::Consumer);
  CHECK_EQ(e[0].consumer.usage, 0xE9);
  e = decode(d, {0xE0, 0xF0, 0x32});
  CHECK_EQ(e.size(), 1);
  CHECK_EQ(e[0].consumer.usage, 0);
}

TEST(keyboard_more_than_six_keys) {
  PS2KeyboardDecoder d;
  auto e = decode(d, {0x1C, 0x32, 0x21, 0x23, 0x24, 0x2B, 0x34});  // A..G
  CHECK_EQ(e.size(), 6);  // the 7th key is ignored
  e = decode(d, {0xF0, 0x34});
  CHECK_EQ(e.size(), 0);
}

TEST(keyboard_input_init_and_leds) {
  FakeDevice dev(FakeDevice::Keyboard);
  PS2KeyboardInput kb(dev);
  RecordingOutput out;
  HIDBridge bridge;
  bridge.addInput(kb);
  bridge.addOutput(out);
  bridge.begin();
  bridge.loop();
  CHECK(kb.isConnected());
  CHECK((dev.written == std::vector<uint8_t>{ps2::CmdReset, ps2::CmdSetLeds, 0x00}));
  CHECK(!out.events.empty() && out.events[0].type == EventType::DeviceAdded);
  CHECK(out.events[0].info.transport == Transport::PS2);
  CHECK_EQ(out.events[0].info.kinds, KindKeyboard | KindConsumer);

  size_t n = dev.written.size();
  dev.send({0x58, 0xF0, 0x58});  // Caps Lock press and release
  bridge.loop();
  CHECK((dev.writtenSince(n) == std::vector<uint8_t>{ps2::CmdSetLeds, ps2::LedCaps}));
  CHECK_EQ(kb.leds(), ps2::LedCaps);
  CHECK_EQ(out.events.size(), 3);
  CHECK_EQ(out.events[1].keyboard.keys[0], 0x39);

  n = dev.written.size();
  dev.send({ps2::BatOk});  // plugged in again
  bridge.loop();
  CHECK((dev.writtenSince(n) == std::vector<uint8_t>{ps2::CmdReset, ps2::CmdSetLeds, ps2::LedCaps}));
}

TEST(keyboard_unplug_and_reconnect) {
  FakeDevice dev(FakeDevice::Keyboard);
  PS2KeyboardInput kb(dev);
  kb.setPingInterval(1);
  RecordingOutput out;
  HIDBridge bridge;
  bridge.addInput(kb);
  bridge.addOutput(out);
  bridge.begin();
  dev.send({0x1C});  // A held
  bridge.loop();
  std::this_thread::sleep_for(std::chrono::milliseconds(3));
  bridge.loop();  // echo answered
  CHECK(kb.isConnected());
  CHECK_EQ(dev.written.back(), ps2::CmdEcho);

  dev.present = false;
  std::this_thread::sleep_for(std::chrono::milliseconds(3));
  bridge.loop();
  bridge.loop();
  CHECK(!kb.isConnected());
  CHECK(out.events.back().type == EventType::DeviceRemoved);
}

TEST(mouse_standard_packets) {
  PS2MouseDecoder d;
  HIDEvent e;
  CHECK(!d.add(0x01, e));  // bit 3 not set: skipped (resync)
  CHECK(!d.add(0x09, e));
  CHECK(!d.add(0x05, e));
  CHECK(d.add(0x03, e));  // left button, x +5, y +3 (up)
  CHECK(e.type == EventType::Mouse);
  CHECK_EQ(e.mouse.buttons, ButtonLeft);
  CHECK_EQ(e.mouse.x, 5);
  CHECK_EQ(e.mouse.y, -3);
  d.add(0x38, e);  // x and y negative
  d.add(0xFB, e);
  CHECK(d.add(0xFE, e));
  CHECK_EQ(e.mouse.x, -5);
  CHECK_EQ(e.mouse.y, 2);
  CHECK_EQ(e.mouse.buttons, 0);
}

TEST(mouse_wheel_and_five_buttons) {
  PS2MouseDecoder d;
  HIDEvent e;
  d.setId(ps2::MouseIdWheel);
  for (uint8_t b : {0x08, 0x00, 0x00}) CHECK(!d.add(b, e));
  CHECK(d.add(0xFF, e));  // z -1: wheel up
  CHECK_EQ(e.mouse.wheel, 1);
  d.setId(ps2::MouseIdFiveButton);
  for (uint8_t b : {0x0C, 0x00, 0x00}) d.add(b, e);
  CHECK(d.add(0x21, e));  // button 5, z +1: wheel down
  CHECK_EQ(e.mouse.buttons, ButtonMiddle | ButtonForward);
  CHECK_EQ(e.mouse.wheel, -1);
}

static std::vector<uint8_t> mouseInit(std::initializer_list<uint8_t> extra) {
  std::vector<uint8_t> v{ps2::CmdReset};
  v.insert(v.end(), extra);
  for (uint8_t b : {ps2::CmdSetSampleRate, (uint8_t)100, ps2::CmdEnableReporting}) v.push_back(b);
  return v;
}

TEST(mouse_input_detects_extensions) {
  const uint8_t R = ps2::CmdSetSampleRate, I = ps2::CmdGetId;
  {
    FakeDevice dev(FakeDevice::Mouse, 0);  // standard mouse
    PS2MouseInput m(dev);
    m.begin();
    CHECK(m.isConnected());
    CHECK_EQ(m.deviceId(), 0);
    CHECK(dev.written == mouseInit({R, 200, R, 100, R, 80, I}));
  }
  {
    FakeDevice dev(FakeDevice::Mouse, 4);
    PS2MouseInput m(dev);
    RecordingOutput out;
    HIDBridge bridge;
    bridge.addInput(m);
    bridge.addOutput(out);
    bridge.begin();
    CHECK_EQ(m.deviceId(), 4);
    CHECK(dev.written == mouseInit({R, 200, R, 100, R, 80, I, R, 200, R, 200, R, 80, I}));
    dev.send({0x09, 0x01, 0x00, 0x0F});  // left, x +1, wheel up
    bridge.loop();
    CHECK_EQ(out.events.size(), 2);
    CHECK(out.events[0].type == EventType::DeviceAdded);
    CHECK(out.events[1].type == EventType::Mouse);
    CHECK_EQ(out.events[1].mouse.x, 1);
    CHECK_EQ(out.events[1].mouse.wheel, 1);

    size_t n = dev.written.size();
    dev.send({ps2::BatOk, 0x00});  // plugged in again
    bridge.loop();
    CHECK(dev.writtenSince(n).size() > 0 && dev.writtenSince(n)[0] == ps2::CmdReset);
    CHECK_EQ(m.deviceId(), 4);
  }
}

TEST(no_device) {
  FakeDevice dev(FakeDevice::Mouse);
  dev.present = false;
  PS2MouseInput m(dev);
  CHECK(m.begin());  // the device may be plugged in later
  CHECK(!m.isConnected());
}

int main() {
  RUN(keyboard_make_and_break);
  RUN(keyboard_modifiers_and_extended_keys);
  RUN(keyboard_typematic_repeat);
  RUN(keyboard_print_screen_and_pause);
  RUN(keyboard_multimedia_keys);
  RUN(keyboard_more_than_six_keys);
  RUN(keyboard_input_init_and_leds);
  RUN(keyboard_unplug_and_reconnect);
  RUN(mouse_standard_packets);
  RUN(mouse_wheel_and_five_buttons);
  RUN(mouse_input_detects_extensions);
  RUN(no_device);
  return testResult();
}
