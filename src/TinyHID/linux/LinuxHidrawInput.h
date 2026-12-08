#pragma once
/**
 * @file LinuxHidrawInput.h
 * @brief Linux hidraw device (/dev/hidrawN): report descriptor + raw reports.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/hidraw.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "../core/HIDInput.h"
#include "../core/HIDReportParser.h"
#include "../core/Logger.h"

namespace thid {

/**
 * @brief Reads the report descriptor and the input reports of a hidraw device.
 *
 * Reports are decoded with HIDReportParser into normalized events. With setRawEvents(true)
 * the descriptor (Descriptor events) and every report (Raw events) are forwarded as well,
 * so an output like LinuxUHIDOutput can recreate the exact device.
 */
class LinuxHidrawInput : public HIDInput {
 public:
  /// Reads the hidraw device at `path`.
  explicit LinuxHidrawInput(const char* path, uint8_t device = 0) : device_(device) {
    strncpy(path_, path, sizeof(path_) - 1);
  }
  ~LinuxHidrawInput() override { close(); }

  /// Also emit Descriptor and Raw events (raw passthrough).
  void setRawEvents(bool on) { raw_ = on; }
  /// Emit normalized events (default true).
  void setNormalizedEvents(bool on) { normalized_ = on; }

  /// Opens the device and parses its report descriptor.
  bool begin() override { return open(); }
  /// Closes the device.
  void end() override { close(); }
  /// True while the device is open.
  bool isConnected() const override { return fd_ >= 0; }
  /// Returns the device path.
  const char* name() const override { return path_; }
  /// Parser of the device's report descriptor.
  const HIDReportParser& parser() const { return parser_; }

  /// Reads and decodes the reports; reopens the device after it was removed.
  void loop() override {
    if (fd_ < 0) {
      if (millis() - lastTry_ > 1000) open();
      return;
    }
    uint8_t buf[THID_RAW_MAX + 1];
    while (true) {
      ssize_t n = ::read(fd_, buf, sizeof(buf));
      if (n < 0) {
        if (errno == EAGAIN || errno == EINTR) return;
        THID_LOGGER.warning("%s: %s", path_, strerror(errno));
        close();
        emit(HIDEvent::makeDeviceRemoved(device_));
        return;
      }
      if (n == 0) return;
      handleReport(buf, (size_t)n);
    }
  }

  /// Processes one report (also usable for tests).
  void handleReport(const uint8_t* r, size_t n) {
    if (raw_) {
      if (parser_.usesReportIds() && n > 0) emit(HIDEvent::makeRaw(r[0], r + 1, n - 1, device_));
      else emit(HIDEvent::makeRaw(0, r, n, device_));
    }
    if (!normalized_) return;
    HIDEvent ev[4];
    int c = parser_.decode(r, n, ev, 4, device_);
    for (int i = 0; i < c; i++) emit(ev[i]);
  }

 private:
  char path_[256] = {0};
  uint8_t device_;
  int fd_ = -1;
  uint32_t lastTry_ = 0;
  bool warned_ = false;
  bool raw_ = false;
  bool normalized_ = true;
  HIDReportParser parser_;

  bool open() {
    lastTry_ = millis();
    fd_ = ::open(path_, O_RDONLY | O_NONBLOCK);
    if (fd_ < 0) {
      if (!warned_) THID_LOGGER.warning("%s: %s", path_, strerror(errno));
      warned_ = true;
      return false;
    }
    warned_ = false;
    int descSize = 0;
    hidraw_report_descriptor desc{};
    if (ioctl(fd_, HIDIOCGRDESCSIZE, &descSize) < 0 || descSize <= 0) {
      THID_LOGGER.error("%s: no report descriptor", path_);
      close();
      return false;
    }
    desc.size = (uint32_t)descSize;
    if (ioctl(fd_, HIDIOCGRDESC, &desc) < 0) {
      THID_LOGGER.error("%s: reading report descriptor failed", path_);
      close();
      return false;
    }
    hidraw_devinfo info{};
    ioctl(fd_, HIDIOCGRAWINFO, &info);
    char name[64] = "";
    ioctl(fd_, HIDIOCGRAWNAME(sizeof(name)), name);
    if (!parser_.parse(desc.value, desc.size))
      THID_LOGGER.warning("%s: descriptor has no keyboard/mouse/gamepad/consumer input", path_);
    Transport t = info.bustype == BUS_BLUETOOTH ? Transport::BLE : (info.bustype == BUS_USB ? Transport::USB : Transport::Linux);
    THID_LOGGER.info("%s: opened '%s' %04x:%04x descriptor %d bytes", path_, name, (uint16_t)info.vendor,
                    (uint16_t)info.product, descSize);
    HIDEvent added = HIDEvent::makeDeviceAdded(t, parser_.kinds(), (uint16_t)info.vendor, (uint16_t)info.product,
                                               name, device_);
    emit(added);
    if (raw_) emitDescriptor(desc.value, desc.size, device_);
    return true;
  }

  void close() {
    if (fd_ >= 0) {
      ::close(fd_);
      fd_ = -1;
    }
  }
};

}  // namespace thid
