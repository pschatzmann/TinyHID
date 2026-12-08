// Report descriptor parser: boot keyboard, composite descriptor round trip,
// 12 bit mouse, gamepad with hat, consumer bitmap, NKRO keyboard.
#include "TestSupport.h"

// Keyboard from the HID specification (appendix B.1), no report ids.
static const uint8_t bootKeyboard[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x05, 0x75, 0x01,
    0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0x95, 0x06,
    0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xC0};

// Mouse with report id 2, 16 buttons, 12 bit X/Y, wheel and AC pan (typical wireless mouse).
static const uint8_t mouse12[] = {
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, 0x85, 0x02, 0x09, 0x01, 0xA1, 0x00, 0x05, 0x09, 0x19, 0x01,
    0x29, 0x10, 0x15, 0x00, 0x25, 0x01, 0x95, 0x10, 0x75, 0x01, 0x81, 0x02, 0x05, 0x01, 0x16, 0x01,
    0xF8, 0x26, 0xFF, 0x07, 0x75, 0x0C, 0x95, 0x02, 0x09, 0x30, 0x09, 0x31, 0x81, 0x06, 0x15, 0x81,
    0x25, 0x7F, 0x75, 0x08, 0x95, 0x01, 0x09, 0x38, 0x81, 0x06, 0x05, 0x0C, 0x0A, 0x38, 0x02, 0x95,
    0x01, 0x81, 0x06, 0xC0, 0xC0};

// Gamepad: X Y Z Rz 0..255, hat 0..7 with null state, 14 buttons, vendor counter.
static const uint8_t gamepad[] = {
    0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35,
    0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95, 0x04, 0x81, 0x02, 0x09, 0x39, 0x15, 0x00, 0x25,
    0x07, 0x35, 0x00, 0x46, 0x3B, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x65, 0x00,
    0x05, 0x09, 0x19, 0x01, 0x29, 0x0E, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0E, 0x81, 0x02,
    0x06, 0x00, 0xFF, 0x09, 0x20, 0x75, 0x06, 0x95, 0x01, 0x81, 0x02, 0xC0};

// Consumer control with one bit per key.
static const uint8_t consumerBits[] = {0x05, 0x0C, 0x09, 0x01, 0xA1, 0x01, 0x85, 0x04, 0x15, 0x00, 0x25,
                                       0x01, 0x75, 0x01, 0x95, 0x04, 0x09, 0xE9, 0x09, 0xEA, 0x09, 0xE2,
                                       0x09, 0xCD, 0x81, 0x02, 0x95, 0x04, 0x81, 0x01, 0xC0};

// NKRO keyboard: modifiers + bitmap for usages 0..0x67.
static const uint8_t nkro[] = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x06, 0x05, 0x07, 0x19, 0xE0,
                               0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
                               0x19, 0x00, 0x29, 0x67, 0x95, 0x68, 0x81, 0x02, 0xC0};

TEST(boot_keyboard) {
  HIDReportParser p;
  CHECK(p.parse(bootKeyboard, sizeof(bootKeyboard)));
  CHECK(!p.usesReportIds());
  CHECK_EQ(p.kinds(), KindKeyboard);
  uint8_t r[8] = {ModLeftShift | ModRightCtrl, 0, 0x04, 0x05, 0, 0, 0, 0};
  HIDEvent ev[4];
  CHECK_EQ(p.decode(r, 8, ev, 4), 1);
  CHECK(ev[0].type == EventType::Keyboard);
  CHECK_EQ(ev[0].keyboard.modifiers, ModLeftShift | ModRightCtrl);
  CHECK_EQ(ev[0].keyboard.keys[0], 0x04);
  CHECK_EQ(ev[0].keyboard.keys[1], 0x05);
  CHECK_EQ(ev[0].keyboard.keys[2], 0);

  uint8_t empty[8] = {0};
  CHECK_EQ(p.decode(empty, 8, ev, 4), 1);  // release is reported as well
  CHECK_EQ(ev[0].keyboard.keys[0], 0);

  uint8_t rollover[8] = {0, 0, 1, 1, 1, 1, 1, 1};
  CHECK_EQ(p.decode(rollover, 8, ev, 4), 0);  // phantom state ignored
}

TEST(composite_descriptor_round_trip) {
  uint8_t desc[kMaxReportDescriptorSize];
  size_t n = buildReportDescriptor(desc, sizeof(desc), PartAll);
  CHECK_EQ(n, reportDescriptorSize(PartAll));
  HIDReportParser p;
  CHECK(p.parse(desc, n));
  CHECK(p.usesReportIds());
  CHECK_EQ(p.kinds(), KindKeyboard | KindMouse | KindConsumer | KindGamepad);

  HIDEvent ev[4];
  uint8_t r[32];

  KeyboardData kb{ModLeftAlt, {0x2C, 0x28, 0, 0, 0, 0}};
  r[0] = ReportKeyboard;
  size_t len = reports::keyboard(kb, r + 1);
  CHECK_EQ(p.decode(r, len + 1, ev, 4), 1);
  CHECK_EQ(ev[0].keyboard.modifiers, ModLeftAlt);
  CHECK_EQ(ev[0].keyboard.keys[0], 0x2C);
  CHECK_EQ(ev[0].keyboard.keys[1], 0x28);

  r[0] = ReportMouse;
  len = reports::mouse(ButtonLeft | ButtonMiddle, -1000, 2000, -3, 4, r + 1);
  CHECK_EQ(p.decode(r, len + 1, ev, 4), 1);
  CHECK(ev[0].type == EventType::Mouse);
  CHECK_EQ(ev[0].mouse.buttons, ButtonLeft | ButtonMiddle);
  CHECK_EQ(ev[0].mouse.x, -1000);
  CHECK_EQ(ev[0].mouse.y, 2000);
  CHECK_EQ(ev[0].mouse.wheel, -3);
  CHECK_EQ(ev[0].mouse.pan, 4);
  CHECK_EQ(ev[0].mouse.absolute, 0);

  r[0] = ReportConsumer;
  len = reports::consumer(0xE9, r + 1);
  CHECK_EQ(p.decode(r, len + 1, ev, 4), 1);
  CHECK(ev[0].type == EventType::Consumer);
  CHECK_EQ(ev[0].consumer.usage, 0xE9);

  r[0] = ReportAbsMouse;
  len = reports::absMouse(ButtonRight, 32767, 16384, 0, r + 1);
  CHECK_EQ(p.decode(r, len + 1, ev, 4), 1);
  CHECK_EQ(ev[0].mouse.absolute, 1);
  CHECK_EQ(ev[0].mouse.buttons, ButtonRight);
  CHECK_EQ(ev[0].mouse.x, 32767);
  CHECK_EQ(ev[0].mouse.y, 16384);

  GamepadData g{};
  g.axes[0] = -32767;
  g.axes[1] = 32767;
  g.axes[5] = 1234;
  g.hat = 6;
  g.buttons = 0x80000005u;
  r[0] = ReportGamepad;
  len = reports::gamepad(g, r + 1);
  CHECK_EQ(p.decode(r, len + 1, ev, 4), 1);
  CHECK(ev[0].type == EventType::Gamepad);
  CHECK_EQ(ev[0].gamepad.axes[0], -32767);
  CHECK_EQ(ev[0].gamepad.axes[1], 32767);
  CHECK_EQ(ev[0].gamepad.axes[5], 1234);
  CHECK_EQ(ev[0].gamepad.hat, 6);
  CHECK_EQ(ev[0].gamepad.buttons, 0x80000005u);

  g.hat = kHatCentered;
  len = reports::gamepad(g, r + 1);
  CHECK_EQ(p.decode(r, len + 1, ev, 4), 1);
  CHECK_EQ(ev[0].gamepad.hat, kHatCentered);

  r[0] = 99;  // unknown report id
  CHECK_EQ(p.decode(r, 8, ev, 4), 0);
}

TEST(mouse_12bit) {
  HIDReportParser p;
  CHECK(p.parse(mouse12, sizeof(mouse12)));
  // buttons 1 + 9, X = -5 (0xFFB), Y = 300 (0x12C), wheel -1, pan 2
  int x = -5 & 0xFFF, y = 300;
  uint8_t r[] = {0x02, 0x01, 0x01, (uint8_t)(x & 0xFF), (uint8_t)(((x >> 8) & 0x0F) | ((y & 0x0F) << 4)),
                 (uint8_t)(y >> 4), 0xFF, 0x02};
  HIDEvent ev[4];
  CHECK_EQ(p.decode(r, sizeof(r), ev, 4), 1);
  CHECK_EQ(ev[0].mouse.buttons, 0x01);  // button 9 does not fit into 8 bits
  CHECK_EQ(ev[0].mouse.x, -5);
  CHECK_EQ(ev[0].mouse.y, 300);
  CHECK_EQ(ev[0].mouse.wheel, -1);
  CHECK_EQ(ev[0].mouse.pan, 2);
}

TEST(gamepad_with_hat) {
  HIDReportParser p;
  CHECK(p.parse(gamepad, sizeof(gamepad)));
  CHECK_EQ(p.kinds(), KindGamepad);
  // X=0 Y=255 Z=128 Rz=64, hat 2 (E), buttons 1 and 14, counter 0x3F
  uint32_t bits = 2 | (1u << 4) | (1u << (4 + 13)) | (0x3Fu << 18);
  uint8_t r[] = {0x01, 0, 255, 128, 64, (uint8_t)bits, (uint8_t)(bits >> 8), (uint8_t)(bits >> 16)};
  HIDEvent ev[4];
  CHECK_EQ(p.decode(r, sizeof(r), ev, 4), 1);
  CHECK(ev[0].type == EventType::Gamepad);
  CHECK_EQ(ev[0].gamepad.axes[0], -32767);
  CHECK_EQ(ev[0].gamepad.axes[1], 32767);
  CHECK(ev[0].gamepad.axes[2] > 0 && ev[0].gamepad.axes[2] < 300);
  CHECK(ev[0].gamepad.axes[5] < -16000);  // Rz
  CHECK_EQ(ev[0].gamepad.hat, 2);
  CHECK_EQ(ev[0].gamepad.buttons, 1u | (1u << 13));

  r[5] = (uint8_t)((r[5] & 0xF0) | 0x0F);  // null state
  CHECK_EQ(p.decode(r, sizeof(r), ev, 4), 1);
  CHECK_EQ(ev[0].gamepad.hat, kHatCentered);
}

TEST(consumer_bitmap) {
  HIDReportParser p;
  CHECK(p.parse(consumerBits, sizeof(consumerBits)));
  HIDEvent ev[4];
  uint8_t r[] = {0x04, 0x02};  // volume down
  CHECK_EQ(p.decode(r, 2, ev, 4), 1);
  CHECK_EQ(ev[0].consumer.usage, 0xEA);
  r[1] = 0;
  CHECK_EQ(p.decode(r, 2, ev, 4), 1);
  CHECK_EQ(ev[0].consumer.usage, 0);
}

TEST(nkro_keyboard) {
  HIDReportParser p;
  CHECK(p.parse(nkro, sizeof(nkro)));
  uint8_t r[1 + 1 + 13] = {0x06, ModLeftCtrl};
  for (uint8_t k : {0x04, 0x1D, 0x2C}) r[2 + k / 8] |= (uint8_t)(1 << (k % 8));
  HIDEvent ev[4];
  CHECK_EQ(p.decode(r, sizeof(r), ev, 4), 1);
  CHECK_EQ(ev[0].keyboard.modifiers, ModLeftCtrl);
  CHECK_EQ(ev[0].keyboard.keys[0], 0x04);
  CHECK_EQ(ev[0].keyboard.keys[1], 0x1D);
  CHECK_EQ(ev[0].keyboard.keys[2], 0x2C);
}

TEST(malformed_descriptor) {
  HIDReportParser p;
  const uint8_t truncated[] = {0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x26, 0xFF};
  CHECK(!p.parse(truncated, sizeof(truncated)));
  CHECK(!p.valid());
  const uint8_t vendorOnly[] = {0x06, 0x00, 0xFF, 0x09, 0x01, 0xA1, 0x01, 0x75, 0x08, 0x95, 0x40, 0x81, 0x02, 0xC0};
  CHECK(!p.parse(vendorOnly, sizeof(vendorOnly)));
}

TEST(boot_mouse) {
  HIDReportParser p;
  p.setBootMouse();
  uint8_t r[] = {0x03, 0xFE, 0x05, 0x01};
  HIDEvent ev[1];
  CHECK_EQ(p.decode(r, 4, ev, 1), 1);
  CHECK_EQ(ev[0].mouse.buttons, 3);
  CHECK_EQ(ev[0].mouse.x, -2);
  CHECK_EQ(ev[0].mouse.y, 5);
  CHECK_EQ(ev[0].mouse.wheel, 1);
}

int main() {
  RUN(boot_keyboard);
  RUN(composite_descriptor_round_trip);
  RUN(mouse_12bit);
  RUN(gamepad_with_hat);
  RUN(consumer_bitmap);
  RUN(nkro_keyboard);
  RUN(malformed_descriptor);
  RUN(boot_mouse);
  return testResult();
}
