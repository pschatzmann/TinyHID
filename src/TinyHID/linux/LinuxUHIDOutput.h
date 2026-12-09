#pragma once
/**
 * @file LinuxUHIDOutput.h
 * @brief Virtual HID devices via /dev/uhid: the composite device, or exact copies (raw passthrough).
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/uhid.h>
#include <poll.h>
#include <unistd.h>

#include "../core/HIDOutput.h"
#include "../core/Logger.h"
#include "../core/ReportOutput.h"

namespace thid {

/// One uhid device.
class UHIDDevice {
 public:
  ~UHIDDevice() { destroy(); }

  /// Creates the virtual device with the report descriptor `desc`.
  bool create(const char* name, const uint8_t* desc, size_t len, uint16_t vid, uint16_t pid, uint16_t bus = BUS_VIRTUAL) {
    destroy();
    if (len > HID_MAX_DESCRIPTOR_SIZE) return false;
    fd_ = ::open("/dev/uhid", O_RDWR | O_CLOEXEC | O_NONBLOCK);
    if (fd_ < 0) {
      THID_LOGGER.error("/dev/uhid: %s", strerror(errno));
      return false;
    }
    uhid_event ev{};
    ev.type = UHID_CREATE2;
    snprintf((char*)ev.u.create2.name, sizeof(ev.u.create2.name), "%s", name);
    memcpy(ev.u.create2.rd_data, desc, len);
    ev.u.create2.rd_size = (uint16_t)len;
    ev.u.create2.bus = bus;
    ev.u.create2.vendor = vid;
    ev.u.create2.product = pid;
    if (!send(ev)) {
      THID_LOGGER.error("uhid: creating '%s' failed: %s", name, strerror(errno));
      destroy();
      return false;
    }
    THID_LOGGER.info("uhid: created '%s' (%u byte descriptor)", name, (unsigned)len);
    return true;
  }

  /// Sends an input report (including the report id byte if the descriptor uses ids).
  bool input(const uint8_t* data, size_t len) {
    if (fd_ < 0 || len > UHID_DATA_MAX) return false;
    uhid_event ev{};
    ev.type = UHID_INPUT2;
    ev.u.input2.size = (uint16_t)len;
    memcpy(ev.u.input2.data, data, len);
    return send(ev);
  }

  /// Handles requests of the kernel (GET_REPORT/SET_REPORT are answered with an error).
  void poll() {
    if (fd_ < 0) return;
    uhid_event ev;
    while (::read(fd_, &ev, sizeof(ev)) > 0) {
      if (ev.type == UHID_GET_REPORT) {
        uhid_event r{};
        r.type = UHID_GET_REPORT_REPLY;
        r.u.get_report_reply.id = ev.u.get_report.id;
        r.u.get_report_reply.err = EIO;
        send(r);
      } else if (ev.type == UHID_SET_REPORT) {
        uhid_event r{};
        r.type = UHID_SET_REPORT_REPLY;
        r.u.set_report_reply.id = ev.u.set_report.id;
        r.u.set_report_reply.err = 0;
        send(r);
      }
    }
  }

  /// Removes the virtual device.
  void destroy() {
    if (fd_ < 0) return;
    uhid_event ev{};
    ev.type = UHID_DESTROY;
    send(ev);
    ::close(fd_);
    fd_ = -1;
  }

  /// True if the virtual device exists.
  bool valid() const { return fd_ >= 0; }

 private:
  int fd_ = -1;
  bool send(const uhid_event& ev) { return ::write(fd_, &ev, sizeof(ev)) == (ssize_t)sizeof(ev); }
};

/**
 * @brief Creates one virtual HID device with the composite descriptor (see HIDDescriptors.h)
 * and sends the normalized events as its reports. Needs write access to /dev/uhid.
 */
class LinuxUHIDOutput : public ReportOutput {
 public:
  /// Creates a virtual device `name` with the selected descriptor parts.
  explicit LinuxUHIDOutput(const char* name = "TinyHID", uint8_t parts = PartKeyboardMouse) : name_(name) {
    setParts(parts);
  }

  /// Creates the virtual device.
  bool begin() override {
    uint8_t desc[kMaxReportDescriptorSize];
    size_t len = descriptor(desc, sizeof(desc));
    return len > 0 && dev_.create(name_, desc, len, 0x1209, 0x0002);
  }
  /// Removes the virtual device.
  void end() override { dev_.destroy(); }
  /// Handles requests of the kernel.
  void loop() override { dev_.poll(); }
  /// True while the virtual device exists.
  bool isConnected() const override { return dev_.valid(); }
  /// Returns "uhid".
  const char* name() const override { return "uhid"; }

 protected:
  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    uint8_t buf[THID_RAW_MAX + 1];
    if (len > THID_RAW_MAX) return false;
    buf[0] = id;
    memcpy(buf + 1, data, len);
    return dev_.input(buf, len + 1);
  }

 private:
  const char* name_;
  UHIDDevice dev_;
};

/**
 * @brief Raw passthrough: recreates every forwarded device from its Descriptor events
 * and sends its Raw reports unchanged. Normalized events are ignored.
 */
class LinuxUHIDPassthroughOutput : public HIDOutput {
 public:
  /// Nothing to start: devices are created when their descriptor arrives.
  bool begin() override { return true; }
  /// Removes all recreated devices.
  void end() override {
    for (auto& s : slots_) s.dev.destroy();
  }
  /// Handles requests of the kernel.
  void loop() override {
    for (auto& s : slots_) s.dev.poll();
  }
  /// Returns "uhid-passthrough".
  const char* name() const override { return "uhid-passthrough"; }
  /// Raw passthrough events only (device info, descriptors, reports).
  uint16_t supportedMask() const override { return kRawEvents; }

  /// Creates, feeds or removes the virtual device of the event's source device.
  bool write(const HIDEvent& e) override {
    switch (e.type) {
      case EventType::DeviceAdded: {
        Slot& s = slot(e.deviceKey());
        s.info = e.info;
        s.descLen = 0;
        return true;
      }
      case EventType::Descriptor: {
        Slot& s = slot(e.deviceKey());
        if (e.descriptor.offset == 0) s.descLen = 0;
        if (e.descriptor.offset != s.descLen || e.descriptor.total > sizeof(s.desc)) return false;
        memcpy(s.desc + s.descLen, e.descriptor.data, e.descriptor.len);
        s.descLen += e.descriptor.len;
        if (s.descLen == e.descriptor.total) {
          char name[64];
          snprintf(name, sizeof(name), "TinyHID %s", s.info.name[0] ? s.info.name : "device");
          s.usesIds = descriptorUsesReportIds(s.desc, s.descLen);
          return s.dev.create(name, s.desc, s.descLen, s.info.vid, s.info.pid);
        }
        return true;
      }
      case EventType::Raw: {
        Slot* s = find(e.deviceKey());
        if (!s || !s->dev.valid()) return false;
        uint8_t buf[THID_RAW_MAX + 1];
        size_t n = 0;
        if (s->usesIds) buf[n++] = e.raw.reportId;
        memcpy(buf + n, e.raw.data, e.raw.len);
        return s->dev.input(buf, n + e.raw.len);
      }
      case EventType::DeviceRemoved: {
        Slot* s = find(e.deviceKey());
        if (s) {
          s->dev.destroy();
          s->used = false;
        }
        return true;
      }
      case EventType::ReleaseAll:
        for (auto& s : slots_)
          if (s.used && (s.key >> 8) == e.source) {
            s.dev.destroy();
            s.used = false;
          }
        return true;
      default:
        return true;
    }
  }

  /// True if the descriptor contains a Report ID item.
  static bool descriptorUsesReportIds(const uint8_t* d, size_t len) {
    size_t i = 0;
    while (i < len) {
      uint8_t p = d[i++];
      if (p == 0xFE) {
        if (i + 1 >= len) break;
        i += 2 + d[i];
        continue;
      }
      uint8_t size = p & 3;
      if (size == 3) size = 4;
      if ((p & 0xFC) == 0x84) return true;
      i += size;
    }
    return false;
  }

 private:
  /// A forwarded source device and the uhid device recreated from its descriptor.
  struct Slot {
    bool used = false;
    uint16_t key = 0;
    DeviceData info{};
    uint8_t desc[THID_MAX_DESCRIPTOR];
    size_t descLen = 0;
    bool usesIds = false;
    UHIDDevice dev;
  };
  Slot slots_[4];

  Slot* find(uint16_t key) {
    for (auto& s : slots_)
      if (s.used && s.key == key) return &s;
    return nullptr;
  }
  Slot& slot(uint16_t key) {
    if (Slot* s = find(key)) return *s;
    for (auto& s : slots_)
      if (!s.used) {
        s.used = true;
        s.key = key;
        s.descLen = 0;
        s.info = DeviceData{};
        return s;
      }
    slots_[0].dev.destroy();
    slots_[0].key = key;
    slots_[0].descLen = 0;
    return slots_[0];
  }
};

}  // namespace thid
