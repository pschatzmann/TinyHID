// Stream transport between two bridges and on one bridge (loopback), link timeout, raw passthrough.
#include "TestSupport.h"

TEST(two_bridges_over_stream_pair) {
  StreamPair<4096> link;
  // device A: test input -> stream
  HIDBridge a;
  TestInput keyboard;
  StreamOutput toB(link.a());
  a.addInput(keyboard);
  a.addOutput(toB);
  // device B: stream -> recorder
  HIDBridge b;
  StreamInput fromA(link.b());
  RecordingOutput out;
  b.addInput(fromA);
  b.addOutput(out);
  CHECK(a.begin());
  CHECK(b.begin());

  uint8_t keys[6] = {0x04, 0, 0, 0, 0, 0};
  HIDEvent k = HIDEvent::makeKeyboard(ModLeftCtrl, keys, 2);
  keyboard.send(k);
  keyboard.send(HIDEvent::makeMouse(1, -20, 30, 1, 0, 2));
  a.loop();
  b.loop();
  CHECK(fromA.isConnected());
  // hello -> ReleaseAll, then the two events
  CHECK_EQ(out.events.size(), 3);
  CHECK(out.events[0].type == EventType::ReleaseAll);
  CHECK(out.events[1].type == EventType::Keyboard);
  CHECK_EQ(out.events[1].keyboard.modifiers, ModLeftCtrl);
  CHECK_EQ(out.events[1].device, 2);  // remote source 0, device 2
  CHECK(out.events[2].type == EventType::Mouse);
  CHECK_EQ(out.events[2].mouse.y, 30);
  CHECK_EQ(fromA.errors(), 0);
  CHECK_EQ(fromA.lost(), 0);
}

TEST(link_timeout_releases_keys) {
  LoopbackStream<1024> loop;
  StreamOutput sender(loop);
  sender.setHeartbeat(0);
  StreamInput receiver(loop);
  receiver.setTimeout(50);
  HIDBridge bridge;
  RecordingOutput out;
  bridge.addInput(receiver);
  bridge.addOutput(out);
  bridge.begin();
  sender.begin();
  uint8_t keys[6] = {0x04, 0, 0, 0, 0, 0};
  sender.write(HIDEvent::makeKeyboard(0, keys));
  bridge.loop();
  CHECK(receiver.isConnected());
  out.events.clear();
  delay(80);
  bridge.loop();
  CHECK(!receiver.isConnected());
  CHECK_EQ(out.events.size(), 1);
  CHECK(out.events[0].type == EventType::ReleaseAll);
}

TEST(heartbeat_keeps_link) {
  LoopbackStream<1024> loop;
  StreamOutput sender(loop);
  sender.setHeartbeat(10);
  StreamInput receiver(loop);
  receiver.setTimeout(60);
  sender.begin();
  receiver.begin();
  uint32_t start = millis();
  while (millis() - start < 200) {
    sender.loop();
    receiver.loop();
    delay(2);
  }
  CHECK(receiver.isConnected());
  CHECK(receiver.frames() > 5);
}

TEST(same_device_loopback_with_raw_passthrough) {
  // input -> StreamOutput -> LoopbackStream -> StreamInput -> recorder, all on one bridge
  LoopbackStream<4096> loop;
  HIDBridge bridge;
  TestInput dev;
  StreamOutput sOut(loop);
  StreamInput sIn(loop);
  RecordingOutput rec(kRawEvents);
  int iDev = bridge.addInput(dev);
  int iStream = bridge.addInput(sIn);
  int oStream = bridge.addOutput(sOut);
  int oRec = bridge.addOutput(rec);
  bridge.route(iDev, oStream);
  bridge.route(iStream, oRec);
  bridge.begin();

  uint8_t desc[kMaxReportDescriptorSize];
  size_t n = buildReportDescriptor(desc, sizeof(desc), PartAll);
  dev.send(HIDEvent::makeDeviceAdded(Transport::USB, KindKeyboard, 1, 2, "kbd"));
  dev.sendDescriptor(desc, n, 0);
  uint8_t report[8] = {0, 0, 0x04};
  dev.send(HIDEvent::makeRaw(ReportKeyboard, report, 8));
  for (int i = 0; i < 4; i++) bridge.loop();

  std::vector<uint8_t> rebuilt;
  int raws = 0, added = 0;
  for (auto& e : rec.events) {
    if (e.type == EventType::Descriptor) {
      CHECK_EQ(e.descriptor.offset, rebuilt.size());
      rebuilt.insert(rebuilt.end(), e.descriptor.data, e.descriptor.data + e.descriptor.len);
      CHECK_EQ(e.descriptor.total, n);
    }
    if (e.type == EventType::Raw) {
      raws++;
      CHECK_EQ(e.raw.reportId, ReportKeyboard);
      CHECK_EQ(e.raw.data[2], 0x04);
    }
    if (e.type == EventType::DeviceAdded) added++;
  }
  CHECK_EQ(added, 1);
  CHECK_EQ(raws, 1);
  CHECK_EQ(rebuilt.size(), n);
  CHECK(memcmp(rebuilt.data(), desc, n) == 0);
}

int main() {
  RUN(two_bridges_over_stream_pair);
  RUN(link_timeout_releases_keys);
  RUN(heartbeat_keeps_link);
  RUN(same_device_loopback_with_raw_passthrough);
  return testResult();
}
