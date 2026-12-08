// Wire format: CRC, COBS, event round trips, resync after corruption.
#include "TestSupport.h"

TEST(crc_known_value) {
  const char* s = "123456789";
  CHECK_EQ(crc16((const uint8_t*)s, 9), 0x29B1);  // CRC-16/CCITT-FALSE check value
}

TEST(cobs_round_trip) {
  srand(1);
  for (int round = 0; round < 500; round++) {
    uint8_t in[300], enc[320], dec[300];
    size_t n = (size_t)(rand() % 300);
    for (size_t i = 0; i < n; i++) in[i] = (round % 3 == 0) ? 0 : (uint8_t)rand();
    size_t e = cobsEncode(in, n, enc);
    CHECK(e <= n + n / 254 + 2);
    CHECK_EQ(enc[e - 1], 0);
    for (size_t i = 0; i + 1 < e; i++) CHECK(enc[i] != 0);
    size_t d = cobsDecode(enc, e - 1, dec, sizeof(dec));
    if (n == 0) continue;
    CHECK_EQ(d, n);
    CHECK(memcmp(in, dec, n) == 0);
  }
}

static HIDEvent roundTrip(const HIDEvent& e, bool* ok) {
  uint8_t buf[wire::MaxEncoded];
  size_t n = FrameCodec::encodeEvent(e, 7, buf);
  FrameReader r;
  bool got = false;
  for (size_t i = 0; i < n; i++) got = r.add(buf[i]);
  HIDEvent out;
  uint8_t seq = 0, ctl = 0;
  *ok = got && FrameCodec::decodeFrame(r.frame(), r.frameSize(), out, seq, ctl) == FrameCodec::Result::Event &&
        seq == 7;
  return out;
}

TEST(event_round_trips) {
  bool ok;
  uint8_t keys[6] = {4, 5, 6, 0, 0, 0};
  HIDEvent k = HIDEvent::makeKeyboard(ModLeftShift, keys, 3);
  k.source = 2;
  HIDEvent r = roundTrip(k, &ok);
  CHECK(ok);
  CHECK(r.type == EventType::Keyboard);
  CHECK_EQ(r.source, 2);
  CHECK_EQ(r.device, 3);
  CHECK_EQ(r.keyboard.modifiers, ModLeftShift);
  CHECK(memcmp(r.keyboard.keys, keys, 6) == 0);

  r = roundTrip(HIDEvent::makeMouse(5, -300, 1200, -2, 1), &ok);
  CHECK(ok);
  CHECK_EQ(r.mouse.buttons, 5);
  CHECK_EQ(r.mouse.x, -300);
  CHECK_EQ(r.mouse.y, 1200);
  CHECK_EQ(r.mouse.wheel, -2);
  CHECK_EQ(r.mouse.pan, 1);
  CHECK_EQ(r.mouse.absolute, 0);

  r = roundTrip(HIDEvent::makeAbsMouse(1, 32767, 0), &ok);
  CHECK(ok);
  CHECK_EQ(r.mouse.absolute, 1);
  CHECK_EQ(r.mouse.x, 32767);

  r = roundTrip(HIDEvent::makeConsumer(0xE9), &ok);
  CHECK(ok);
  CHECK_EQ(r.consumer.usage, 0xE9);

  int16_t axes[6] = {-32767, 32767, 0, 100, -100, 5};
  r = roundTrip(HIDEvent::makeGamepad(axes, 3, 0x80000001u), &ok);
  CHECK(ok);
  CHECK(memcmp(r.gamepad.axes, axes, sizeof(axes)) == 0);
  CHECK_EQ(r.gamepad.hat, 3);
  CHECK_EQ(r.gamepad.buttons, 0x80000001u);

  uint8_t raw[THID_RAW_MAX];
  for (int i = 0; i < THID_RAW_MAX; i++) raw[i] = (uint8_t)i;  // includes 0x00 bytes
  r = roundTrip(HIDEvent::makeRaw(9, raw, THID_RAW_MAX), &ok);
  CHECK(ok);
  CHECK_EQ(r.raw.reportId, 9);
  CHECK_EQ(r.raw.len, THID_RAW_MAX);
  CHECK(memcmp(r.raw.data, raw, THID_RAW_MAX) == 0);

  r = roundTrip(HIDEvent::makeDeviceAdded(Transport::BLE, KindKeyboard | KindMouse, 0x1234, 0xABCD, "My Keyboard"), &ok);
  CHECK(ok);
  CHECK(r.info.transport == Transport::BLE);
  CHECK_EQ(r.info.kinds, KindKeyboard | KindMouse);
  CHECK_EQ(r.info.vid, 0x1234);
  CHECK_EQ(r.info.pid, 0xABCD);
  CHECK(strcmp(r.info.name, "My Keyboard") == 0);

  r = roundTrip(HIDEvent::makeReleaseAll(), &ok);
  CHECK(ok);
  CHECK(r.type == EventType::ReleaseAll);

  HIDEvent d;
  d.type = EventType::Descriptor;
  d.descriptor.offset = 48;
  d.descriptor.total = 100;
  d.descriptor.len = kDescriptorChunk;
  memset(d.descriptor.data, 0xA5, kDescriptorChunk);
  r = roundTrip(d, &ok);
  CHECK(ok);
  CHECK_EQ(r.descriptor.offset, 48);
  CHECK_EQ(r.descriptor.total, 100);
  CHECK_EQ(r.descriptor.data[kDescriptorChunk - 1], 0xA5);
}

TEST(resync_after_garbage_and_corruption) {
  uint8_t keys[6] = {0x1E, 0, 0, 0, 0, 0};
  uint8_t a[wire::MaxEncoded], b[wire::MaxEncoded];
  size_t na = FrameCodec::encodeEvent(HIDEvent::makeKeyboard(0, keys), 1, a);
  size_t nb = FrameCodec::encodeEvent(HIDEvent::makeMouse(0, 1, 2), 2, b);

  std::vector<uint8_t> wire;
  const uint8_t garbage[] = {0x11, 0x22, 0x00, 0x33};
  wire.insert(wire.end(), garbage, garbage + sizeof(garbage));
  std::vector<uint8_t> corrupted(a, a + na);
  corrupted[3] ^= 0x40;  // breaks the CRC
  wire.insert(wire.end(), corrupted.begin(), corrupted.end());
  wire.insert(wire.end(), a, a + na);
  wire.insert(wire.end(), b, b + nb);

  FrameReader r;
  int events = 0, errors = 0;
  for (uint8_t c : wire) {
    if (!r.add(c)) continue;
    HIDEvent e;
    uint8_t seq, ctl;
    if (FrameCodec::decodeFrame(r.frame(), r.frameSize(), e, seq, ctl) == FrameCodec::Result::Event) events++;
    else errors++;
  }
  CHECK_EQ(events, 2);
  CHECK(errors + (int)r.errors() >= 2);  // garbage frame + corrupted frame
}

TEST(control_frames) {
  uint8_t buf[wire::MaxEncoded];
  size_t n = FrameCodec::encodeControl(wire::FrameHello, 0, "TinyHID", buf);
  FrameReader r;
  bool got = false;
  for (size_t i = 0; i < n; i++) got = r.add(buf[i]);
  CHECK(got);
  HIDEvent e;
  uint8_t seq, ctl = 0;
  CHECK(FrameCodec::decodeFrame(r.frame(), r.frameSize(), e, seq, ctl) == FrameCodec::Result::Control);
  CHECK_EQ(ctl, wire::FrameHello);
}

int main() {
  RUN(crc_known_value);
  RUN(cobs_round_trip);
  RUN(event_round_trips);
  RUN(resync_after_garbage_and_corruption);
  RUN(control_frames);
  return testResult();
}
