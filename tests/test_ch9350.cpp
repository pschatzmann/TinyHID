// CH9350 protocol: frames from the datasheet, key value frames, resync, output frames.
#include "TestSupport.h"

/// Records what is written; read() returns what the test queued.
class FakeSerial : public Stream {
 public:
  std::vector<uint8_t> written, toRead;
  size_t pos = 0;
  size_t write(uint8_t b) override {
    written.push_back(b);
    return 1;
  }
  size_t write(const uint8_t* d, size_t n) override {
    written.insert(written.end(), d, d + n);
    return n;
  }
  using Print::write;
  int available() override { return (int)(toRead.size() - pos); }
  int read() override { return pos < toRead.size() ? toRead[pos++] : -1; }
  int peek() override { return pos < toRead.size() ? toRead[pos] : -1; }
  void queue(std::initializer_list<uint8_t> b) { toRead.insert(toRead.end(), b); }
  void queue(const uint8_t* d, size_t n) { toRead.insert(toRead.end(), d, d + n); }
};

struct Rig {
  FakeSerial serial;
  CH9350Input in{serial};
  RecordingOutput out;
  HIDBridge bridge;
  Rig() {
    bridge.addInput(in);
    bridge.addOutput(out);
    bridge.begin();
  }
  std::vector<HIDEvent> of(EventType t) {
    std::vector<HIDEvent> r;
    for (auto& e : out.events)
      if (e.type == t) r.push_back(e);
    return r;
  }
};

TEST(state2_keyboard_frames_from_datasheet) {
  Rig r;
  r.serial.queue({0x57, 0xAB, 0x01, 0x00, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x00, 0x00});  // space pressed
  r.serial.queue({0x57, 0xAB, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});  // released
  r.bridge.loop();
  auto kb = r.of(EventType::Keyboard);
  CHECK_EQ(kb.size(), 2);
  CHECK_EQ(kb[0].keyboard.keys[0], 0x2C);
  CHECK_EQ(kb[1].keyboard.keys[0], 0);
  CHECK_EQ(r.of(EventType::DeviceAdded).size(), 1);
}

TEST(state2_and_state3_mouse) {
  Rig r;
  r.serial.queue({0x57, 0xAB, 0x02, 0x01, 0xFB, 0x0A, 0xFF});                    // left, x=-5, y=10, wheel -1
  r.serial.queue({0x57, 0xAB, 0x04, 0x01, 0x02, 0xFF, 0x03, 0x00, 0x02, 0x00});  // abs right, x=0x3FF, y=0x200
  r.bridge.loop();
  auto m = r.of(EventType::Mouse);
  CHECK_EQ(m.size(), 2);
  CHECK_EQ(m[0].mouse.buttons, 1);
  CHECK_EQ(m[0].mouse.x, -5);
  CHECK_EQ(m[0].mouse.y, 10);
  CHECK_EQ(m[0].mouse.wheel, -1);
  CHECK_EQ(m[1].mouse.absolute, 1);
  CHECK_EQ(m[1].mouse.buttons, 2);
  CHECK_EQ(m[1].mouse.x, 32767);
  CHECK(m[1].mouse.y > 16000 && m[1].mouse.y < 16500);
}

TEST(state0_key_value_frames) {
  Rig r;
  uint8_t f[32];
  uint8_t kbd[8] = {ModLeftShift, 0, 0x04, 0, 0, 0, 0, 0};
  uint8_t flag = (ch9350proto::FlagKeyboard << 4) | (0x02 << 1) | 1;  // keyboard, BIOS, port 2
  size_t n = ch9350proto::buildKeyValueFrame(ch9350proto::CmdKeyValueState0, flag, kbd, 8, 0x10, f);
  r.serial.queue(f, n);
  uint8_t mouse[4] = {0x04, 0x03, 0xFD, 0x00};
  flag = (ch9350proto::FlagMouse << 4) | (0x02 << 1);  // mouse, BIOS, port 1
  n = ch9350proto::buildKeyValueFrame(ch9350proto::CmdKeyValueState0, flag, mouse, 4, 0x11, f);
  r.serial.queue(f, n);
  r.bridge.loop();
  auto kb = r.of(EventType::Keyboard);
  CHECK_EQ(kb.size(), 1);
  CHECK_EQ(kb[0].device, 1);
  CHECK_EQ(kb[0].keyboard.modifiers, ModLeftShift);
  CHECK_EQ(kb[0].keyboard.keys[0], 0x04);
  auto m = r.of(EventType::Mouse);
  CHECK_EQ(m.size(), 1);
  CHECK_EQ(m[0].device, 0);
  CHECK_EQ(m[0].mouse.buttons, 4);
  CHECK_EQ(m[0].mouse.x, 3);
  CHECK_EQ(m[0].mouse.y, -3);
  CHECK_EQ(r.of(EventType::DeviceAdded).size(), 2);
}

TEST(report_protocol_mouse_16bit) {
  Rig r;
  uint8_t f[32];
  uint8_t mouse[6] = {0x01, 0x2C, 0x01, 0x9C, 0xFF, 0x01};  // x=300, y=-100, wheel 1
  uint8_t flag = (ch9350proto::FlagMouse << 4) | (0x01 << 1);     // mouse, HID protocol
  size_t n = ch9350proto::buildKeyValueFrame(ch9350proto::CmdKeyValueState0, flag, mouse, 6, 1, f);
  r.serial.queue(f, n);
  r.bridge.loop();
  auto m = r.of(EventType::Mouse);
  CHECK_EQ(m.size(), 1);
  CHECK_EQ(m[0].mouse.x, 300);
  CHECK_EQ(m[0].mouse.y, -100);
  CHECK_EQ(m[0].mouse.wheel, 1);
}

TEST(checksum_error_and_resync) {
  Rig r;
  uint8_t f[32];
  uint8_t kbd[8] = {0, 0, 0x05, 0, 0, 0, 0, 0};
  uint8_t flag = (ch9350proto::FlagKeyboard << 4) | (0x02 << 1);
  size_t n = ch9350proto::buildKeyValueFrame(ch9350proto::CmdKeyValueState0, flag, kbd, 8, 3, f);
  f[n - 1] ^= 0xFF;  // bad checksum
  r.serial.queue({0x00, 0x57, 0x12, 0x57});  // garbage
  r.serial.queue(f, n);
  r.serial.queue({0x57, 0xAB, 0x01, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00});
  r.bridge.loop();
  auto kb = r.of(EventType::Keyboard);
  CHECK_EQ(kb.size(), 1);
  CHECK_EQ(kb[0].keyboard.keys[0], 0x06);
  CHECK(r.in.errors() >= 1);
}

TEST(status_request_reply_and_disconnect) {
  Rig r;
  r.in.setKeyboardLeds(0x02);
  r.serial.queue({0x57, 0xAB, 0x82, 0xA3});
  r.serial.queue({0x57, 0xAB, 0x01, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00});
  r.serial.queue({0x57, 0xAB, 0x86});
  r.bridge.loop();
  CHECK_EQ(r.serial.written.size(), 11);
  CHECK_EQ(r.serial.written[2], 0x12);
  CHECK_EQ(r.serial.written[7], 0x02);
  CHECK_EQ(r.serial.written[8], 0x80);
  CHECK_EQ(r.serial.written[10], 0x20);
  CHECK_EQ(r.of(EventType::DeviceRemoved).size(), 1);
}

TEST(output_frames) {
  FakeSerial s;
  CH9350Output out(s);
  out.begin();
  uint8_t k[6] = {0x2C, 0, 0, 0, 0, 0};
  out.write(HIDEvent::makeKeyboard(0, k));
  const uint8_t expectKb[] = {0x57, 0xAB, 0x01, 0x00, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x00, 0x00};
  CHECK_EQ(s.written.size(), sizeof(expectKb));
  CHECK(memcmp(s.written.data(), expectKb, sizeof(expectKb)) == 0);

  s.written.clear();
  out.write(HIDEvent::makeMouse(1, 300, -5, 0));  // split into 127 + 127 + 46
  CHECK_EQ(s.written.size(), 3 * 7);
  CHECK_EQ(s.written[2], 0x02);
  CHECK_EQ(s.written[3], 1);
  CHECK_EQ((int8_t)s.written[4], 127);
  CHECK_EQ((int8_t)s.written[5], -5);
  CHECK_EQ((int8_t)s.written[7 + 4], 127);
  CHECK_EQ((int8_t)s.written[14 + 4], 46);

  s.written.clear();
  out.write(HIDEvent::makeReleaseAll());
  CHECK(s.written.size() >= 11);  // keyboard release + button release
  CHECK_EQ(s.written[5], 0);

  // LED state from the reply of the module
  s.queue({0x57, 0xAB, 0x12, 0x00, 0x00, 0x00, 0x00, 0x03, 0x80, 0xA0, 0x20});
  out.loop();
  CHECK_EQ(out.keyboardLeds(), 0x03);

  FakeSerial s2;
  CH9350Output abs(s2);
  abs.setAbsolute(true);
  abs.write(HIDEvent::makeAbsMouse(0, 32767, 0));
  CHECK_EQ(s2.written.size(), 10);
  CHECK_EQ(s2.written[2], 0x04);
  CHECK_EQ(s2.written[3], 0x01);
  CHECK_EQ(s2.written[5] | (s2.written[6] << 8), 0x3FF);
  CHECK_EQ(s2.written[7] | (s2.written[8] << 8), 0);
}

TEST(output_to_input_loop) {
  // what the output writes in Simple format is what a lower module in state 2 sends
  FakeSerial s;
  CH9350Output out(s);
  uint8_t k[6] = {0x1E, 0x1F, 0, 0, 0, 0};
  out.write(HIDEvent::makeKeyboard(ModRightAlt, k));
  out.write(HIDEvent::makeMouse(ButtonRight, -7, 9, 1));
  Rig r;
  r.serial.queue(s.written.data(), s.written.size());
  r.bridge.loop();
  auto kb = r.of(EventType::Keyboard);
  CHECK_EQ(kb.size(), 1);
  CHECK_EQ(kb[0].keyboard.modifiers, ModRightAlt);
  CHECK_EQ(kb[0].keyboard.keys[1], 0x1F);
  auto m = r.of(EventType::Mouse);
  CHECK_EQ(m.size(), 1);
  CHECK_EQ(m[0].mouse.x, -7);
  CHECK_EQ(m[0].mouse.buttons, ButtonRight);
}

int main() {
  RUN(state2_keyboard_frames_from_datasheet);
  RUN(state2_and_state3_mouse);
  RUN(state0_key_value_frames);
  RUN(report_protocol_mouse_16bit);
  RUN(checksum_error_and_resync);
  RUN(status_request_reply_and_disconnect);
  RUN(output_frames);
  RUN(output_to_input_loop);
  return testResult();
}
