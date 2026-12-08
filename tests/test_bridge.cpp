// Bridge routing, queue, state merging, report output, text sink.
#include <thread>

#include "TestSupport.h"

static const uint8_t keysA[6] = {0x04, 0, 0, 0, 0, 0};
static const uint8_t keysB[6] = {0x05, 0, 0, 0, 0, 0};

TEST(default_routing_all_to_all) {
  HIDBridge bridge;
  TestInput in1, in2;
  RecordingOutput out1, out2(eventMask(EventType::Mouse));
  bridge.addInput(in1);
  bridge.addInput(in2);
  bridge.addOutput(out1);
  bridge.addOutput(out2);
  CHECK(bridge.begin());
  in1.send(HIDEvent::makeKeyboard(0, keysA));
  in2.send(HIDEvent::makeMouse(0, 1, 1));
  bridge.loop();
  CHECK_EQ(out1.events.size(), 2);
  CHECK_EQ(out2.events.size(), 1);  // only supports mouse
  CHECK_EQ(out1.events[0].source, 0);
  CHECK_EQ(out1.events[1].source, 1);
}

TEST(explicit_routes) {
  HIDBridge bridge;
  TestInput in1, in2;
  RecordingOutput out1, out2;
  bridge.addInput(in1);
  bridge.addInput(in2);
  bridge.addOutput(out1);
  bridge.addOutput(out2);
  bridge.route(in1, out1);
  bridge.route(in2, out2, eventMask(EventType::Mouse));
  in1.send(HIDEvent::makeKeyboard(0, keysA));
  in2.send(HIDEvent::makeKeyboard(0, keysB));
  in2.send(HIDEvent::makeMouse(0, 1, 1));
  bridge.loop();
  CHECK_EQ(out1.events.size(), 1);
  CHECK_EQ(out1.events[0].keyboard.keys[0], 0x04);
  CHECK_EQ(out2.events.size(), 1);
  CHECK(out2.events[0].type == EventType::Mouse);
}

TEST(queue_full_merges_mouse_moves) {
  HIDBridge bridge;
  TestInput in;
  RecordingOutput out;
  bridge.addInput(in);
  bridge.addOutput(out);
  for (int i = 0; i < THID_QUEUE_SIZE + 20; i++) in.send(HIDEvent::makeMouse(0, 1, 2));
  bridge.loop();
  CHECK_EQ(out.events.size(), THID_QUEUE_SIZE);
  int sumX = 0;
  for (auto& e : out.events) sumX += e.mouse.x;
  CHECK_EQ(sumX, THID_QUEUE_SIZE + 20);  // nothing lost
  CHECK_EQ(bridge.droppedEvents(), 0);
}

TEST(events_from_other_thread) {
  HIDBridge bridge;
  TestInput in;
  RecordingOutput out;
  bridge.addInput(in);
  bridge.addOutput(out);
  std::thread t([&] {
    for (int i = 0; i < 1000; i++) {
      in.send(HIDEvent::makeConsumer((uint16_t)(i + 1)));
      if (i % 16 == 0) std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
  });
  while (out.events.size() + bridge.droppedEvents() < 1000) bridge.loop();
  t.join();
  bridge.loop();
  CHECK_EQ(out.events.size() + bridge.droppedEvents(), 1000);
}

TEST(input_state_merges_devices) {
  InputState s;
  HIDEvent a = HIDEvent::makeKeyboard(ModLeftShift, keysA, 0);
  HIDEvent b = HIDEvent::makeKeyboard(0, keysB, 1);
  CHECK(s.apply(a));
  CHECK(s.apply(b));
  CHECK_EQ(s.keyboard().modifiers, ModLeftShift);
  CHECK_EQ(s.keyboard().keys[0], 0x04);
  CHECK_EQ(s.keyboard().keys[1], 0x05);
  CHECK(s.apply(HIDEvent::makeDeviceRemoved(0)));
  CHECK_EQ(s.keyboard().modifiers, 0);
  CHECK_EQ(s.keyboard().keys[0], 0x05);
  HIDEvent all = HIDEvent::makeReleaseAll();
  CHECK(s.apply(all));
  CHECK(!s.anyPressed());
}

TEST(report_output) {
  RecordingReportOutput out;
  out.setParts(PartAll);
  CHECK(out.supports(EventType::Gamepad));
  out.write(HIDEvent::makeKeyboard(0, keysA, 0));
  out.write(HIDEvent::makeKeyboard(0, keysB, 1));  // second keyboard
  CHECK_EQ(out.reports.size(), 2);
  CHECK_EQ(out.reports[1].id, ReportKeyboard);
  CHECK_EQ(out.reports[1].data[2], 0x04);
  CHECK_EQ(out.reports[1].data[3], 0x05);
  out.write(HIDEvent::makeKeyboard(0, keysB, 1));  // unchanged: no report
  CHECK_EQ(out.reports.size(), 2);

  out.write(HIDEvent::makeMouse(ButtonLeft, 10, -10));
  CHECK_EQ(out.reports.back().id, ReportMouse);
  CHECK_EQ(out.reports.back().data[0], ButtonLeft);

  out.write(HIDEvent::makeConsumer(0xCD));
  CHECK_EQ(out.reports.back().id, ReportConsumer);
  CHECK_EQ(out.reports.back().data[0], 0xCD);

  size_t before = out.reports.size();
  out.write(HIDEvent::makeReleaseAll());  // source 0: everything above
  bool kbReleased = false, btnReleased = false, consReleased = false;
  for (size_t i = before; i < out.reports.size(); i++) {
    auto& r = out.reports[i];
    if (r.id == ReportKeyboard) kbReleased = r.data[2] == 0 && r.data[3] == 0;
    if (r.id == ReportMouse) btnReleased = r.data[0] == 0;
    if (r.id == ReportConsumer) consReleased = r.data[0] == 0 && r.data[1] == 0;
  }
  CHECK(kbReleased);
  CHECK(btnReleased);
  CHECK(consReleased);

  RecordingReportOutput kbOnly;
  kbOnly.setParts(PartKeyboard);
  CHECK(!kbOnly.supports(EventType::Mouse));
  CHECK(kbOnly.supports(EventType::Keyboard));
}

static std::vector<std::string> g_lines;
static void onLine(const char* line, uint16_t, void*) { g_lines.push_back(line); }

TEST(keyboard_text_sink) {
  KeyboardTextSink sink(onLine);
  auto type = [&](uint8_t mod, uint8_t key) {
    uint8_t k[6] = {key, 0, 0, 0, 0, 0};
    sink.write(HIDEvent::makeKeyboard(mod, k));
    uint8_t none[6] = {0};
    sink.write(HIDEvent::makeKeyboard(0, none));
  };
  type(ModLeftShift, 0x0B);  // H
  type(0, 0x0C);             // i
  type(ModLeftShift, 0x1E);  // !
  type(0, 0x27);             // 0
  type(0, 0x28);             // Enter
  CHECK_EQ(g_lines.size(), 1);
  CHECK(g_lines[0] == "Hi!0");
  // holding a key produces it once
  uint8_t k[6] = {0x04, 0, 0, 0, 0, 0};
  sink.write(HIDEvent::makeKeyboard(0, k));
  sink.write(HIDEvent::makeKeyboard(0, k));
  type(0, 0x58);  // keypad Enter
  CHECK_EQ(g_lines.size(), 2);
  CHECK(g_lines[1] == "a");
}

TEST(callback_output) {
  HIDBridge bridge;
  TestInput in;
  std::vector<HIDEvent> seen;
  CallbackOutput all([](const HIDEvent& e, void* ctx) { ((std::vector<HIDEvent>*)ctx)->push_back(e); }, &seen);
  int mouseCount = 0;
  CallbackOutput mice([](const HIDEvent&, void* ctx) { (*(int*)ctx)++; }, &mouseCount, eventMask(EventType::Mouse));
  CallbackOutput none;  // no callback set
  bridge.addInput(in);
  bridge.addOutput(all);
  bridge.addOutput(mice);
  bridge.addOutput(none);
  CHECK(bridge.begin());
  in.send(HIDEvent::makeKeyboard(0, keysA));
  in.send(HIDEvent::makeMouse(0, 2, 3));
  bridge.loop();
  CHECK_EQ(seen.size(), 2);
  CHECK_EQ(seen[0].type, EventType::Keyboard);
  CHECK_EQ(seen[0].keyboard.keys[0], 0x04);
  CHECK_EQ(seen[1].mouse.y, 3);
  CHECK_EQ(mouseCount, 1);
}

int main() {
  RUN(default_routing_all_to_all);
  RUN(explicit_routes);
  RUN(queue_full_merges_mouse_moves);
  RUN(events_from_other_thread);
  RUN(input_state_merges_devices);
  RUN(report_output);
  RUN(keyboard_text_sink);
  RUN(callback_output);
  return testResult();
}
