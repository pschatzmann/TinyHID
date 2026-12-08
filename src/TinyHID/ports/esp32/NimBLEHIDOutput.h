#pragma once
/**
 * @file NimBLEHIDOutput.h
 * @brief BLE HID peripheral (keyboard/mouse/consumer/gamepad) with NimBLE-Arduino.
 *
 * Needs the NimBLE-Arduino library (2.x). Works on every ESP32 with BLE
 * (ESP32, S3, C3, C6, H2) and on other NimBLE-Arduino targets.
 */
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>

#include "../../core/Logger.h"
#include "../../core/ReportOutput.h"

namespace thid {

/**
 * @brief Advertises as a BLE HID device and sends the events as reports to the connected host.
 *
 * Uses the composite descriptor (see HIDDescriptors.h), parts selected with setParts()
 * (default keyboard, mouse, consumer). Pairing uses "Just Works" with bonding.
 * If NimBLE is already initialized (e.g. by NimBLEHIDInput) the device name is not changed.
 */
class NimBLEHIDOutput : public ReportOutput, private NimBLEServerCallbacks {
 public:
  /// BLE HID device that advertises as `deviceName` with the selected descriptor parts.
  explicit NimBLEHIDOutput(const char* deviceName = "TinyHID", uint8_t parts = PartKeyboardMouse)
      : deviceName_(deviceName) {
    setParts(parts);
  }

  /// USB vendor/product id reported in the PnP characteristic.
  void setVidPid(uint16_t vid, uint16_t pid) {
    vid_ = vid;
    pid_ = pid;
  }
  /// BLE appearance (default 0x03C0 generic HID, 0x03C1 keyboard, 0x03C2 mouse, 0x03C4 gamepad).
  void setAppearance(uint16_t a) { appearance_ = a; }

  /// Initializes NimBLE, creates the HID service and starts advertising.
  bool begin() override {
    if (!NimBLEDevice::isInitialized()) NimBLEDevice::init(deviceName_);
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    server_ = NimBLEDevice::createServer();
    server_->setCallbacks(this, false);
    server_->advertiseOnDisconnect(true);

    hid_ = new NimBLEHIDDevice(server_);
    hid_->setManufacturer("TinyHID");
    hid_->setPnp(0x02, vid_, pid_, 0x0100);
    hid_->setHidInfo(0x00, 0x01);
    descLen_ = descriptor(desc_, sizeof(desc_));
    hid_->setReportMap(desc_, (uint16_t)descLen_);
    for (uint8_t id = ReportKeyboard; id <= ReportGamepad; id++) {
      if (parts() & partOf(id)) inputs_[id] = hid_->getInputReport(id);
    }
    if (parts() & PartKeyboard) hid_->getOutputReport(ReportKeyboard);  // LED report
    hid_->setBatteryLevel(100);
    server_->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->setAppearance(appearance_);
    adv->addServiceUUID(hid_->getHidService()->getUUID());
    adv->setName(deviceName_);
    adv->enableScanResponse(true);
    bool ok = adv->start();
    THID_LOGGER.info("ble-hid: advertising as '%s'", deviceName_);
    return ok;
  }

  /// True while a host is connected.
  bool isConnected() const override { return connected_; }
  /// Returns "ble-hid".
  const char* name() const override { return "ble-hid"; }

 protected:
  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    if (!connected_ || id > ReportGamepad || !inputs_[id]) return false;
    inputs_[id]->setValue(data, len);
    return inputs_[id]->notify();
  }

 private:
  const char* deviceName_;
  uint16_t vid_ = 0x1209, pid_ = 0x0003;
  uint16_t appearance_ = 0x03C0;
  NimBLEServer* server_ = nullptr;
  NimBLEHIDDevice* hid_ = nullptr;
  NimBLECharacteristic* inputs_[ReportGamepad + 1] = {};
  uint8_t desc_[kMaxReportDescriptorSize];
  size_t descLen_ = 0;
  volatile bool connected_ = false;

  static uint8_t partOf(uint8_t id) {
    switch (id) {
      case ReportKeyboard: return PartKeyboard;
      case ReportMouse: return PartMouse;
      case ReportConsumer: return PartConsumer;
      case ReportAbsMouse: return PartAbsMouse;
      case ReportGamepad: return PartGamepad;
      default: return 0;
    }
  }

  void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
    connected_ = true;
    NimBLEDevice::startSecurity(info.getConnHandle());
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override { connected_ = false; }
};

}  // namespace thid
