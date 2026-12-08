#pragma once
/**
 * @file LinuxDeviceFinder.h
 * @brief Finds evdev and hidraw devices by name, Bluetooth address or vendor/product id
 * (from sysfs, no root needed), and an input that follows them across reconnects.
 */
#include <dirent.h>
#include <linux/input.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include "LinuxEvdevInput.h"
#include "LinuxHidrawInput.h"

namespace thid {

/// One evdev or hidraw device as described in sysfs.
struct LinuxDeviceInfo {
  std::string path;  ///< /dev/input/eventN or /dev/hidrawN
  std::string name;
  std::string uniq;  ///< Bluetooth address of BT devices, serial number of some USB devices
  uint16_t bus = 0;  ///< BUS_USB, BUS_BLUETOOTH ...
  uint16_t vendor = 0;
  uint16_t product = 0;
  uint8_t kinds = 0;  ///< DeviceKind bits (evdev only)
  bool hidraw = false;

  /// Name of the bus type, e.g. "usb" or "bluetooth".
  const char* busName() const {
    switch (bus) {
      case BUS_USB: return "usb";
      case BUS_BLUETOOTH: return "bluetooth";
      case BUS_I8042: return "i8042";
      case BUS_VIRTUAL: return "virtual";
      case BUS_HOST: return "host";
      case BUS_I2C: return "i2c";
      default: return "other";
    }
  }
};

/**
 * @brief Lists and matches Linux input devices.
 *
 * Selector syntax (see matches()):
 * - `/dev/...`           exact device path
 * - `AA:BB:CC:DD:EE:FF`  Bluetooth address (sysfs `uniq`), case insensitive
 * - `id=046d:c52b`       USB/Bluetooth vendor and product id
 * - anything else        part of the device name, case insensitive
 */
class LinuxDeviceFinder {
 public:
  /// Lists all evdev devices (/dev/input/event*).
  static std::vector<LinuxDeviceInfo> evdevDevices() {
    std::vector<LinuxDeviceInfo> r;
    for (auto& entry : listDir("/sys/class/input", "event")) {
      std::string dev = "/sys/class/input/" + entry + "/device/";
      LinuxDeviceInfo d;
      d.path = "/dev/input/" + entry;
      d.name = readLine(dev + "name");
      d.uniq = readLine(dev + "uniq");
      d.bus = (uint16_t)strtoul(readLine(dev + "id/bustype").c_str(), nullptr, 16);
      d.vendor = (uint16_t)strtoul(readLine(dev + "id/vendor").c_str(), nullptr, 16);
      d.product = (uint16_t)strtoul(readLine(dev + "id/product").c_str(), nullptr, 16);
      d.kinds = kindsFromSysfs(dev + "capabilities/");
      r.push_back(d);
    }
    return r;
  }

  /// Lists all hidraw devices (/dev/hidraw*).
  static std::vector<LinuxDeviceInfo> hidrawDevices() {
    std::vector<LinuxDeviceInfo> r;
    for (auto& entry : listDir("/sys/class/hidraw", "hidraw")) {
      LinuxDeviceInfo d;
      d.hidraw = true;
      d.path = "/dev/" + entry;
      FILE* f = fopen(("/sys/class/hidraw/" + entry + "/device/uevent").c_str(), "r");
      if (!f) continue;
      char line[256];
      while (fgets(line, sizeof(line), f)) {
        std::string l = trim(line);
        if (l.rfind("HID_NAME=", 0) == 0) d.name = l.substr(9);
        else if (l.rfind("HID_UNIQ=", 0) == 0) d.uniq = l.substr(9);
        else if (l.rfind("HID_ID=", 0) == 0) {
          unsigned bus = 0, vid = 0, pid = 0;
          sscanf(l.c_str() + 7, "%x:%x:%x", &bus, &vid, &pid);
          d.bus = (uint16_t)bus;
          d.vendor = (uint16_t)vid;
          d.product = (uint16_t)pid;
        }
      }
      fclose(f);
      r.push_back(d);
    }
    return r;
  }

  /// True if the device matches the selector (syntax see class description).
  static bool matches(const LinuxDeviceInfo& d, const std::string& sel) {
    if (sel.empty()) return false;
    if (sel[0] == '/') return d.path == sel;
    if (isMac(sel)) return lower(d.uniq) == lower(sel);
    if (sel.rfind("id=", 0) == 0) {
      unsigned vid = 0, pid = 0;
      if (sscanf(sel.c_str() + 3, "%x:%x", &vid, &pid) != 2) return false;
      return d.vendor == vid && d.product == pid;
    }
    return lower(d.name).find(lower(sel)) != std::string::npos;
  }

  /// Lists the evdev or hidraw devices that match the selector `sel`.
  static std::vector<LinuxDeviceInfo> find(const std::string& sel, bool hidraw) {
    std::vector<LinuxDeviceInfo> r;
    for (auto& d : hidraw ? hidrawDevices() : evdevDevices())
      if (matches(d, sel)) r.push_back(d);
    return r;
  }

  /// Prints all evdev and hidraw devices.
  static void list(Print& out) {
    out.println("evdev devices (--in evdev:SELECTOR):");
    for (auto& d : evdevDevices()) print(out, d);
    out.println("hidraw devices (--in hidraw:SELECTOR):");
    for (auto& d : hidrawDevices()) print(out, d);
  }

  /// True if `s` is a Bluetooth address (AA:BB:CC:DD:EE:FF).
  static bool isMac(const std::string& s) {
    if (s.size() != 17) return false;
    for (size_t i = 0; i < s.size(); i++) {
      if (i % 3 == 2) {
        if (s[i] != ':') return false;
      } else if (!isxdigit((unsigned char)s[i])) {
        return false;
      }
    }
    return true;
  }

 private:
  static void print(Print& out, const LinuxDeviceInfo& d) {
    out.printf("  %-18s %-9s %04x:%04x %-17s %s", d.path.c_str(), d.busName(), d.vendor, d.product,
               d.uniq.empty() ? "-" : d.uniq.c_str(), d.name.c_str());
    if (d.kinds & KindKeyboard) out.print(" [keyboard]");
    if (d.kinds & KindMouse) out.print(" [mouse]");
    if (d.kinds & KindConsumer) out.print(" [consumer]");
    if (d.kinds & KindGamepad) out.print(" [gamepad]");
    out.println();
  }

  static std::vector<std::string> listDir(const char* dir, const char* prefix) {
    std::vector<std::string> r;
    DIR* d = opendir(dir);
    if (!d) return r;
    while (dirent* de = readdir(d))
      if (strncmp(de->d_name, prefix, strlen(prefix)) == 0) r.push_back(de->d_name);
    closedir(d);
    size_t n = strlen(prefix);
    std::sort(r.begin(), r.end(), [n](const std::string& a, const std::string& b) {
      return atoi(a.c_str() + n) < atoi(b.c_str() + n);
    });
    return r;
  }

  static std::string trim(const std::string& s) {
    size_t e = s.find_last_not_of(" \r\n\t");
    return e == std::string::npos ? std::string() : s.substr(0, e + 1);
  }

  static std::string readLine(const std::string& path) {
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return {};
    char buf[256] = "";
    if (!fgets(buf, sizeof(buf), f)) buf[0] = 0;
    fclose(f);
    return trim(buf);
  }

  static std::string lower(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
  }

  /// Parses a sysfs capability bitmap (hex words, most significant first).
  static std::vector<unsigned long> bitmap(const std::string& path) {
    std::vector<unsigned long> words;
    std::string s = readLine(path);
    size_t pos = 0;
    while (pos < s.size()) {
      size_t e = s.find(' ', pos);
      if (e == std::string::npos) e = s.size();
      words.push_back(strtoul(s.substr(pos, e - pos).c_str(), nullptr, 16));
      pos = e + 1;
    }
    std::reverse(words.begin(), words.end());
    return words;
  }

  static bool bit(const std::vector<unsigned long>& w, int b) {
    size_t bits = 8 * sizeof(unsigned long);
    return (size_t)b / bits < w.size() && ((w[b / bits] >> (b % bits)) & 1);
  }

  static uint8_t kindsFromSysfs(const std::string& caps) {
    auto key = bitmap(caps + "key"), rel = bitmap(caps + "rel"), abs = bitmap(caps + "abs");
    uint8_t k = 0;
    if (bit(key, KEY_A) && bit(key, KEY_Z)) k |= KindKeyboard;
    if (bit(key, KEY_VOLUMEUP) || bit(key, KEY_PLAYPAUSE)) k |= KindConsumer;
    if (bit(rel, REL_X) && bit(rel, REL_Y)) k |= KindMouse;
    bool pad = bit(key, BTN_GAMEPAD) || bit(key, BTN_JOYSTICK);
    if (pad && bit(abs, ABS_X)) k |= KindGamepad;
    if (!pad && bit(abs, ABS_X) && bit(abs, ABS_Y) && (bit(key, BTN_TOUCH) || bit(key, BTN_LEFT))) k |= KindMouse;
    return k;
  }
};

/**
 * @brief Reads all evdev (or hidraw) devices that match a selector, and picks up devices
 * that appear later, e.g. a Bluetooth mouse that reconnects under a new /dev/input/eventN.
 *
 * Each matching node gets its own device slot (HIDEvent::device). Selector syntax: see
 * LinuxDeviceFinder. Example: `LinuxMatchInput mouse("AA:BB:CC:DD:EE:FF");`
 */
class LinuxMatchInput : public HIDInput, private HIDEventSink {
 public:
  /// Type of the device nodes to match.
  enum class Kind : uint8_t { Evdev, Hidraw };

  /// Opens all devices matching `selector` (path, Bluetooth address, id=VID:PID or name).
  explicit LinuxMatchInput(const char* selector, Kind kind = Kind::Evdev) : sel_(selector), kind_(kind) {
    name_ = (kind == Kind::Hidraw ? "hidraw:" : "evdev:") + sel_;
  }

  /// evdev: grab the devices exclusively.
  void setGrab(bool on) { grab_ = on; }
  /// hidraw: also emit Descriptor and Raw events.
  void setRawEvents(bool on) { raw_ = on; }
  /// How often sysfs is checked for new devices (ms, default 1000).
  void setRescanInterval(uint32_t ms) { rescanMs_ = ms; }

  /// Opens the matching devices (more are picked up in loop()).
  bool begin() override {
    rescan();
    if (children_.empty()) THID_LOGGER.info("%s: no matching device yet, waiting", name_.c_str());
    return true;
  }

  /// Closes all devices.
  void end() override { children_.clear(); }

  /// Reads the devices, drops removed ones and rescans for new ones.
  void loop() override {
    for (auto& c : children_) c.input->loop();
    // drop devices that went away; they already emitted DeviceRemoved
    children_.erase(std::remove_if(children_.begin(), children_.end(),
                                   [](const Child& c) { return !c.input->isConnected(); }),
                    children_.end());
    if (millis() - lastScan_ >= rescanMs_) rescan();
  }

  /// True while at least one matching device is open.
  bool isConnected() const override { return !children_.empty(); }
  /// Returns "evdev:SELECTOR" or "hidraw:SELECTOR".
  const char* name() const override { return name_.c_str(); }
  /// Number of open device nodes.
  size_t deviceCount() const { return children_.size(); }

 private:
  /// An opened device node that matches the selector.
  struct Child {
    std::string path;
    uint8_t slot;
    std::unique_ptr<HIDInput> input;
  };
  std::string sel_, name_;
  Kind kind_;
  bool grab_ = false, raw_ = false;
  uint32_t rescanMs_ = 1000, lastScan_ = 0;
  std::vector<Child> children_;
  std::vector<std::string> failed_;  // paths that could not be opened (not retried until they vanish)

  void onEvent(const HIDEvent& e) override { emit(e); }

  void rescan() {
    lastScan_ = millis();
    auto found = LinuxDeviceFinder::find(sel_, kind_ == Kind::Hidraw);
    // forget failures of nodes that disappeared
    failed_.erase(std::remove_if(failed_.begin(), failed_.end(),
                                 [&](const std::string& p) {
                                   return std::none_of(found.begin(), found.end(),
                                                       [&](const LinuxDeviceInfo& d) { return d.path == p; });
                                 }),
                  failed_.end());
    for (auto& d : found) {
      bool open = std::any_of(children_.begin(), children_.end(), [&](const Child& c) { return c.path == d.path; });
      bool failed = std::find(failed_.begin(), failed_.end(), d.path) != failed_.end();
      if (open || failed) continue;
      uint8_t slot = freeSlot();
      std::unique_ptr<HIDInput> in;
      if (kind_ == Kind::Hidraw) {
        auto* h = new LinuxHidrawInput(d.path.c_str(), slot);
        h->setRawEvents(raw_);
        in.reset(h);
      } else {
        in.reset(new LinuxEvdevInput(d.path.c_str(), grab_, slot));
      }
      in->setSink(this, 0);
      if (!in->begin()) {
        failed_.push_back(d.path);
        continue;
      }
      children_.push_back(Child{d.path, slot, std::move(in)});
    }
  }

  uint8_t freeSlot() const {
    for (uint8_t s = 0;; s++)
      if (std::none_of(children_.begin(), children_.end(), [s](const Child& c) { return c.slot == s; })) return s;
  }
};

}  // namespace thid
