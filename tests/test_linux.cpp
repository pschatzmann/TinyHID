// Linux integration: TCP streams (always), uinput -> evdev and uhid -> hidraw through
// the kernel (only with access to /dev/uinput, /dev/uhid and /dev/input; skipped otherwise).
#include <dirent.h>
#include <signal.h>

#include "TestSupport.h"

TEST(keymap_round_trip) {
  for (int u = 4; u <= 0x65; u++) {
    uint16_t key = linuxkeys::keyFromHid((uint8_t)u);
    if (!key) continue;
    uint8_t back = linuxkeys::hidFromKey(key);
    // 0x32 (non-US #) shares KEY_BACKSLASH with 0x31
    CHECK(back == u || (u == 0x32 && back == 0x31));
  }
  CHECK_EQ(linuxkeys::keyFromHid(0xE0), KEY_LEFTCTRL);
  CHECK_EQ(linuxkeys::keyFromHid(0xE7), KEY_RIGHTMETA);
  CHECK_EQ(linuxkeys::keyFromHid(0x04), KEY_A);
  CHECK_EQ(linuxkeys::keyFromConsumer(0xE9), KEY_VOLUMEUP);
}

TEST(tcp_stream_between_bridges) {
  TcpServerStream server(47123);
  CHECK(server.begin());
  TcpClientStream client("127.0.0.1", 47123);

  HIDBridge sender;
  TestInput in;
  StreamOutput out(client);
  sender.addInput(in);
  sender.addOutput(out);

  HIDBridge receiver;
  StreamInput sin(server);
  RecordingOutput rec;
  receiver.addInput(sin);
  receiver.addOutput(rec);
  receiver.begin();

  CHECK(client.poll());
  sender.begin();  // hello
  uint8_t keys[6] = {0x05, 0, 0, 0, 0, 0};
  in.send(HIDEvent::makeKeyboard(0, keys));
  sender.loop();
  uint32_t start = millis();
  while (rec.events.size() < 2 && millis() - start < 2000) {
    receiver.loop();
    delay(1);
  }
  CHECK_EQ(rec.events.size(), 2);
  if (rec.events.size() == 2) {
    CHECK(rec.events[0].type == EventType::ReleaseAll);
    CHECK_EQ(rec.events[1].keyboard.keys[0], 0x05);
  }
}

static bool findDevice(const char* dir, const char* prefix, const char* wantedName, char* path, size_t size) {
  DIR* d = opendir(dir);
  if (!d) return false;
  bool found = false;
  while (dirent* de = readdir(d)) {
    if (strncmp(de->d_name, prefix, strlen(prefix)) != 0) continue;
    char p[300];
    snprintf(p, sizeof(p), "%s/%s", dir, de->d_name);
    int fd = open(p, O_RDONLY | O_NONBLOCK);
    if (fd < 0) continue;
    char name[128] = "";
    if (strcmp(prefix, "event") == 0) ioctl(fd, EVIOCGNAME(sizeof(name)), name);
    else ioctl(fd, HIDIOCGRAWNAME(sizeof(name)), name);
    close(fd);
    if (strcmp(name, wantedName) == 0) {
      snprintf(path, size, "%s", p);
      found = true;
      break;
    }
  }
  closedir(d);
  return found;
}

static bool g_skipped = false;

TEST(uinput_to_evdev) {
  if (access("/dev/uinput", W_OK) != 0) {
    printf("  skipped: no write access to /dev/uinput\n");
    g_skipped = true;
    return;
  }
  LinuxUInputOutput uin("THID-Test");
  CHECK(uin.begin());
  uint8_t none[6] = {0};
  uin.write(HIDEvent::makeKeyboard(0, none));  // creates the device (no change -> no keys)
  uint8_t a[6] = {0x04, 0, 0, 0, 0, 0};
  uin.write(HIDEvent::makeKeyboard(0, a));  // creates device
  uin.write(HIDEvent::makeKeyboard(0, none));
  delay(300);  // udev creates the node
  char path[300];
  if (!findDevice("/dev/input", "event", "THID-Test keyboard/mouse", path, sizeof(path))) {
    printf("  skipped: created device not readable in /dev/input\n");
    g_skipped = true;
    return;
  }
  LinuxEvdevInput ev(path);
  HIDBridge bridge;
  RecordingOutput rec;
  bridge.addInput(ev);
  bridge.addOutput(rec);
  CHECK(bridge.begin());
  uint8_t keys[6] = {0x05, 0, 0, 0, 0, 0};
  uin.write(HIDEvent::makeKeyboard(ModLeftShift, keys));
  uin.write(HIDEvent::makeMouse(ButtonLeft, 3, -4, 1));
  uin.write(HIDEvent::makeConsumer(0xE9));
  uin.write(HIDEvent::makeReleaseAll());
  uint32_t start = millis();
  bool kb = false, mouse = false, cons = false, released = false;
  while (millis() - start < 1000 && !(kb && mouse && cons && released)) {
    bridge.loop();
    for (auto& e : rec.events) {
      if (e.type == EventType::Keyboard && e.keyboard.keys[0] == 0x05 && e.keyboard.modifiers == ModLeftShift) kb = true;
      if (e.type == EventType::Mouse && e.mouse.x == 3 && e.mouse.y == -4 && e.mouse.buttons == ButtonLeft) mouse = true;
      if (e.type == EventType::Consumer && e.consumer.usage == 0xE9) cons = true;
      if (kb && e.type == EventType::Keyboard && e.keyboard.keys[0] == 0 && e.keyboard.modifiers == 0) released = true;
    }
    delay(5);
  }
  CHECK(kb);
  CHECK(mouse);
  CHECK(cons);
  CHECK(released);
}

TEST(uhid_to_hidraw) {
  if (access("/dev/uhid", W_OK) != 0) {
    printf("  skipped: no write access to /dev/uhid\n");
    g_skipped = true;
    return;
  }
  LinuxUHIDOutput uhid("THID-Test-UHID", PartAll);
  CHECK(uhid.begin());
  for (int i = 0; i < 30; i++) {
    uhid.loop();
    delay(10);
  }
  char path[300];
  if (!findDevice("/dev", "hidraw", "THID-Test-UHID", path, sizeof(path))) {
    printf("  skipped: created device not readable in /dev/hidraw*\n");
    g_skipped = true;
    return;
  }
  LinuxHidrawInput raw(path);
  HIDBridge bridge;
  RecordingOutput rec;
  bridge.addInput(raw);
  bridge.addOutput(rec);
  CHECK(bridge.begin());
  CHECK_EQ(raw.parser().kinds(), KindKeyboard | KindMouse | KindConsumer | KindGamepad);
  int16_t axes[6] = {100, -100, 0, 0, 0, 32767};
  uhid.write(HIDEvent::makeGamepad(axes, 2, 0x11));
  uhid.write(HIDEvent::makeMouse(0, -9, 8, 0));
  uint32_t start = millis();
  bool pad = false, mouse = false;
  while (millis() - start < 1000 && !(pad && mouse)) {
    bridge.loop();
    uhid.loop();
    for (auto& e : rec.events) {
      if (e.type == EventType::Gamepad && e.gamepad.hat == 2 && e.gamepad.buttons == 0x11 &&
          e.gamepad.axes[5] == 32767)
        pad = true;
      if (e.type == EventType::Mouse && e.mouse.x == -9 && e.mouse.y == 8) mouse = true;
    }
    delay(5);
  }
  CHECK(pad);
  CHECK(mouse);
}

TEST(device_finder_selectors) {
  LinuxDeviceInfo d;
  d.path = "/dev/input/event7";
  d.name = "Logitech MX Master 3";
  d.uniq = "aa:bb:cc:dd:ee:0f";
  d.vendor = 0x046d;
  d.product = 0xb023;
  CHECK(LinuxDeviceFinder::matches(d, "/dev/input/event7"));
  CHECK(!LinuxDeviceFinder::matches(d, "/dev/input/event1"));
  CHECK(LinuxDeviceFinder::matches(d, "mx master"));
  CHECK(!LinuxDeviceFinder::matches(d, "keyboard"));
  CHECK(LinuxDeviceFinder::matches(d, "AA:BB:CC:DD:EE:0F"));
  CHECK(!LinuxDeviceFinder::matches(d, "AA:BB:CC:DD:EE:00"));
  CHECK(LinuxDeviceFinder::matches(d, "id=046D:B023"));
  CHECK(!LinuxDeviceFinder::matches(d, "id=046d:c52b"));
  CHECK(!LinuxDeviceFinder::matches(d, ""));
  CHECK(LinuxDeviceFinder::isMac("01:23:45:67:89:ab"));
  CHECK(!LinuxDeviceFinder::isMac("01:23:45:67:89"));
  CHECK(!LinuxDeviceFinder::isMac("01-23-45-67-89-ab"));
  // sysfs listing works without root
  for (auto& e : LinuxDeviceFinder::evdevDevices()) CHECK(e.path.rfind("/dev/input/event", 0) == 0);
  for (auto& h : LinuxDeviceFinder::hidrawDevices()) CHECK(h.path.rfind("/dev/hidraw", 0) == 0);
}

TEST(match_input_follows_device) {
  // a selector that matches nothing waits without errors
  LinuxMatchInput none("no such device 1234");
  CHECK(none.begin());
  none.loop();
  CHECK(!none.isConnected());
  if (access("/dev/uinput", W_OK) != 0) {
    printf("  skipped: no write access to /dev/uinput\n");
    g_skipped = true;
    return;
  }
  LinuxMatchInput in("THID-Hotplug");
  in.setRescanInterval(50);
  HIDBridge bridge;
  RecordingOutput rec(kAllEvents);
  bridge.addInput(in);
  bridge.addOutput(rec);
  CHECK(bridge.begin());
  auto count = [&](EventType t) {
    int n = 0;
    for (auto& e : rec.events) n += e.type == t;
    return n;
  };
  auto waitFor = [&](EventType t, int n) {
    uint32_t start = millis();
    while (millis() - start < 2000 && count(t) < n) {
      bridge.loop();
      delay(5);
    }
    return count(t) >= n;
  };
  for (int round = 1; round <= 2; round++) {  // device appears, goes away, comes back
    LinuxUInputOutput uin("THID-Hotplug");
    CHECK(uin.begin());
    uint8_t a[6] = {0x04, 0, 0, 0, 0, 0}, none6[6] = {0};
    uin.write(HIDEvent::makeKeyboard(0, a));  // creates the device
    if (!waitFor(EventType::DeviceAdded, round)) {
      printf("  skipped: created device not readable in /dev/input\n");
      g_skipped = true;
      return;
    }
    delay(50);
    uin.write(HIDEvent::makeKeyboard(0, a));
    uin.write(HIDEvent::makeKeyboard(0, none6));
    CHECK(waitFor(EventType::Keyboard, round));
    uin.end();
    CHECK(waitFor(EventType::DeviceRemoved, round));
  }
}

int main() {
  signal(SIGPIPE, SIG_IGN);
  RUN(keymap_round_trip);
  RUN(tcp_stream_between_bridges);
  RUN(uinput_to_evdev);
  RUN(uhid_to_hidraw);
  RUN(device_finder_selectors);
  RUN(match_input_follows_device);
  int r = testResult();
  if (r == 0 && g_skipped) printf("some kernel tests were skipped (run as root to include them)\n");
  return r;
}
