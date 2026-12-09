// thid-bridge: TinyHID as a Linux command line program.
//
//   thid-bridge --in evdev:/dev/input/event3 --out tcp:192.168.1.20:7000
//   thid-bridge --in "evdev:MX Master" --in evdev:AA:BB:CC:DD:EE:FF --out uinput
//   thid-bridge --in tcp-listen:7000 --out uinput
//   thid-bridge --in ch9350:/dev/ttyUSB0 --out console
//   thid-bridge --in hidraw:/dev/hidraw2:raw --out uhid-raw
//   thid-bridge --list
//
// Every --in is routed to every --out.
#include <signal.h>

#include <memory>
#include <string>
#include <vector>

#include "TinyHID.h"
#if THID_WITH_DBUS
#include "TinyHID/linux/LinuxBLEHIDOutput.h"
#endif

#ifndef THID_VERSION
#define THID_VERSION "dev"
#endif

static volatile bool g_running = true;
static void onSignal(int) { g_running = false; }

static void printUsage() {
  printf(
      "usage: thid-bridge [-v] [-q] --in SPEC ... --out SPEC ...\n"
      "       thid-bridge --list | --help | --version\n\n"
      "inputs:\n"
      "  evdev:DEV[:grab]         Linux input device; grab: exclusive (not seen by the desktop)\n"
      "  hidraw:DEV[:raw]         Linux hidraw device; raw also forwards descriptor and reports\n"
      "      DEV is a path (/dev/input/event3, /dev/hidraw2), a Bluetooth address\n"
      "      (AA:BB:CC:DD:EE:FF), id=VID:PID (id=046d:c52b) or a part of the device name.\n"
      "      All matching devices are used; devices that appear later (reconnected\n"
      "      Bluetooth devices) are picked up automatically. See --list.\n"
      "  serial:PATH[:BAUD]       TinyHID frames from a serial port (default 115200)\n"
      "  tcp:HOST:PORT            TinyHID frames from a TCP server\n"
      "  tcp-listen:PORT          TinyHID frames from a TCP client\n"
      "  stdin                    TinyHID frames from stdin\n"
      "  ch9350:PATH[:BAUD]       CH9350 module in lower computer mode (USB keyboard/mouse)\n"
      "outputs:\n"
      "  uinput                   virtual keyboard/mouse/gamepad (/dev/uinput)\n"
      "  uhid                     virtual HID device with the TinyHID descriptor (/dev/uhid)\n"
      "  uhid-raw                 recreate forwarded devices from their descriptors (raw passthrough)\n"
      "  ble[:NAME][:agent]       BLE keyboard/mouse/consumer/gamepad via BlueZ (default name\n"
      "                           TinyHID); agent: accept all pairing requests (no PIN)\n"
      "  console                  print the events\n"
      "  text                     print the typed text lines (barcode scanners)\n"
      "  serial:PATH[:BAUD]       TinyHID frames to a serial port\n"
      "  tcp:HOST:PORT            TinyHID frames to a TCP server\n"
      "  tcp-listen:PORT          TinyHID frames to a TCP client\n"
      "  stdout                   TinyHID frames to stdout\n"
      "  ch9350:PATH[:BAUD][:abs] CH9350 module in upper computer mode (states 2/3)\n"
      "options:\n"
      "  -v  debug logging   -q  errors only\n"
      "  -l, --list     list evdev and hidraw devices (path, bus, id, Bluetooth address, name)\n\n"
      "Every --in is routed to every --out. Device access needs root or the udev rules\n"
      "in tools/thid-bridge/70-thid-bridge.rules (see README).\n");
}

static std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> parts;
  size_t start = 0;
  while (true) {
    size_t p = s.find(':', start);
    parts.push_back(s.substr(start, p - start));
    if (p == std::string::npos) break;
    start = p + 1;
  }
  return parts;
}

/// Owns everything created from the command line.
struct App {
  HIDBridge bridge;
  std::vector<std::unique_ptr<HIDInput>> inputs;
  std::vector<std::unique_ptr<HIDOutput>> outputs;
  std::vector<std::unique_ptr<FdStream>> streams;
  std::vector<std::unique_ptr<PosixSerialStream>> serials;
  std::vector<StreamOutput*> streamOutputs;

  FdStream* openStream(const std::vector<std::string>& p, bool& ok) {
    ok = true;
    const std::string& kind = p[0];
    if ((kind == "serial" || kind == "ch9350") && p.size() >= 2) {
      uint32_t baud = p.size() >= 3 && isdigit((unsigned char)p[2][0]) ? (uint32_t)std::stoul(p[2]) : 115200;
      auto* s = new PosixSerialStream(p[1].c_str(), baud);
      streams.emplace_back(s);
      ok = s->begin();
      return s;
    }
    if (kind == "tcp" && p.size() >= 3) {
      auto* s = new TcpClientStream(p[1].c_str(), (uint16_t)std::stoi(p[2]));
      streams.emplace_back(s);
      s->onConnect([](void* ref) { ((App*)ref)->resendHello(); }, this);
      s->poll();
      return s;
    }
    if (kind == "tcp-listen" && p.size() >= 2) {
      auto* s = new TcpServerStream((uint16_t)std::stoi(p[1]));
      streams.emplace_back(s);
      s->onConnect([](void* ref) { ((App*)ref)->resendHello(); }, this);
      ok = s->begin();
      return s;
    }
    if (kind == "stdin" || kind == "stdout") {
      auto* s = new StdioStream();
      streams.emplace_back(s);
      return s;
    }
    ok = false;
    return nullptr;
  }

  void resendHello() {
    for (auto* o : streamOutputs) o->begin();
  }

  bool addInput(const std::string& spec) {
    auto p = split(spec);
    const std::string& kind = p[0];
    HIDInput* in = nullptr;
    if ((kind == "evdev" || kind == "hidraw") && p.size() >= 2) {
      // the device may contain ':' (Bluetooth address): everything after "kind:" minus the option
      std::string dev = spec.substr(kind.size() + 1);
      const std::string option = kind == "evdev" ? ":grab" : ":raw";
      bool opt = dev.size() > option.size() && dev.compare(dev.size() - option.size(), option.size(), option) == 0;
      if (opt) dev.erase(dev.size() - option.size());
      if (dev.empty()) return false;
      if (dev[0] == '/') {  // fixed path: reopened when it comes back
        if (kind == "evdev") {
          in = new LinuxEvdevInput(dev.c_str(), opt);
        } else {
          auto* h = new LinuxHidrawInput(dev.c_str());
          h->setRawEvents(opt);
          in = h;
        }
      } else {
        auto* m = new LinuxMatchInput(dev.c_str(), kind == "evdev" ? LinuxMatchInput::Kind::Evdev
                                                                   : LinuxMatchInput::Kind::Hidraw);
        m->setGrab(kind == "evdev" && opt);
        m->setRawEvents(kind == "hidraw" && opt);
        auto found = LinuxDeviceFinder::find(dev, kind == "hidraw");
        for (auto& d : found) THID_LOGGER.info("%s: matches %s '%s'", spec.c_str(), d.path.c_str(), d.name.c_str());
        in = m;
      }
    } else {
      bool ok;
      FdStream* s = openStream(p, ok);
      if (!s || !ok) return false;
      if (kind == "ch9350") in = new CH9350Input(*s);
      else in = new StreamInput(*s, strdup(spec.c_str()));
    }
    if (!in) return false;
    inputs.emplace_back(in);
    return bridge.addInput(*in) >= 0;
  }

  bool addOutput(const std::string& spec) {
    auto p = split(spec);
    const std::string& kind = p[0];
    HIDOutput* out = nullptr;
    if (kind == "uinput") out = new LinuxUInputOutput();
    else if (kind == "uhid") out = new LinuxUHIDOutput("TinyHID", PartAll);
    else if (kind == "uhid-raw") out = new LinuxUHIDPassthroughOutput();
    else if (kind == "console") out = new PrintOutput(Serial);
    else if (kind == "ble") {
#if THID_WITH_DBUS
      std::string devName = "TinyHID";
      bool agent = false;
      for (size_t k = 1; k < p.size(); k++) {
        if (p[k] == "agent") agent = true;
        else if (!p[k].empty()) devName = p[k];
      }
      auto* b = new LinuxBLEHIDOutput(strdup(devName.c_str()), PartKeyboardMouse);
      b->setPairingAgent(agent);
      out = b;
#else
      fprintf(stderr, "ble: thid-bridge was built without libdbus-1\n");
      return false;
#endif
    }
    else if (kind == "text") {
      out = new KeyboardTextSink([](const char* line, uint16_t dev, void*) {
        printf("[%u:%u] %s\n", dev >> 8, dev & 0xFF, line);
        fflush(stdout);
      });
    } else {
      bool ok;
      FdStream* s = openStream(p, ok);
      if (!s || !ok) return false;
      if (kind == "ch9350") {
        auto* c = new CH9350Output(*s);
        c->setAbsolute(p.size() >= 4 && p[3] == "abs");
        out = c;
      } else {
        auto* so = new StreamOutput(*s, strdup(spec.c_str()));
        streamOutputs.push_back(so);
        out = so;
      }
    }
    if (!out) return false;
    outputs.emplace_back(out);
    return bridge.addOutput(*out) >= 0;
  }
};

int main(int argc, char** argv) {
  signal(SIGINT, onSignal);
  signal(SIGTERM, onSignal);
  signal(SIGPIPE, SIG_IGN);

  // logging goes to stderr, so stdout can carry frames
  static FdStream logOut(-1, 2);
  Logger::LogLevel level = Logger::LogLevel::Info;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-v")) level = Logger::LogLevel::Debug;
    if (!strcmp(argv[i], "-q")) level = Logger::LogLevel::Error;
  }
  THID_LOGGER.begin(logOut, level);

  App app;
  int nIn = 0, nOut = 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--list" || a == "-l") {
      LinuxDeviceFinder::list(Serial);
      return 0;
    } else if (a == "--version") {
      printf("thid-bridge %s\n", THID_VERSION);
      return 0;
    } else if (a == "-h" || a == "--help") {
      printUsage();
      return 0;
    } else if ((a == "--in" || a == "-i") && i + 1 < argc) {
      if (!app.addInput(argv[++i])) {
        fprintf(stderr, "invalid or unavailable input: %s\n", argv[i]);
        return 1;
      }
      nIn++;
    } else if ((a == "--out" || a == "-o") && i + 1 < argc) {
      if (!app.addOutput(argv[++i])) {
        fprintf(stderr, "invalid or unavailable output: %s\n", argv[i]);
        return 1;
      }
      nOut++;
    } else if (a != "-v" && a != "-q") {
      printUsage();
      return 1;
    }
  }
  if (nIn == 0 || nOut == 0) {
    printUsage();
    return 1;
  }
  if (!app.bridge.begin()) fprintf(stderr, "warning: not everything could be started\n");
  while (g_running) {
    app.bridge.loop();
    delay(1);
  }
  app.bridge.end();
  return 0;
}
