#pragma once
/**
 * @file NimBLEHIDInput.h
 * @brief BLE HID host (central): connects to BLE keyboards, mice, remotes and gamepads.
 *
 * Needs the NimBLE-Arduino library (2.x).
 */
#include <NimBLEDevice.h>

#include "../../core/HIDInput.h"
#include "../../core/HIDReportParser.h"
#include "../../core/Logger.h"

#ifndef THID_BLE_MAX_DEVICES
#define THID_BLE_MAX_DEVICES 3
#endif

namespace thid {

/**
 * @brief BLE HID host (central) for ESP32 chips with BLE: connects to BLE keyboards, mice,
 * media remotes, barcode scanners and gamepads and emits their input as events.
 *
 * How it works:
 * 1. Scans continuously while a slot is free. A device is accepted if it advertises the HID
 *    service (0x1812) or a HID appearance (0x03C0..0x03CF), or if it is already bonded
 *    (bonded devices often reconnect with directed advertising, which carries no service).
 *    With setNameFilter() only devices whose name contains the text are accepted.
 * 2. Connects, pairs and bonds ("Just Works": no PIN, no display). Bonds are stored in
 *    flash (NVS) by NimBLE, so a device reconnects after a restart without pairing mode.
 * 3. Reads the report map, parses it with HIDReportParser, and subscribes to every input
 *    report (identified by the report reference descriptor 0x2908).
 * 4. Emits DeviceAdded, then the normalized events of every report (Keyboard, Mouse,
 *    Consumer, Gamepad). With setRawEvents(true) also the report map (Descriptor events)
 *    and the original reports (Raw events), e.g. to forward the exact device.
 * 5. On disconnect it emits DeviceRemoved (the bridge then releases the keys of this device)
 *    and scans again.
 *
 * Several devices: up to THID_BLE_MAX_DEVICES (default 3) at the same time; HIDEvent::device
 * is the slot index (0, 1, 2), so events of different devices can be told apart. NimBLE-Arduino
 * also limits the connections (CONFIG_BT_NIMBLE_MAX_CONNECTIONS, default 3), shared with a
 * NimBLEHIDOutput in the same sketch.
 *
 * Usage:
 * @code
 * NimBLEHIDInput bleIn;               // any HID device
 * bleIn.setNameFilter("Keyboard K380"); // optional
 * bridge.addInput(bleIn);
 * @endcode
 * Put the device into pairing mode the first time. To forget all paired devices call
 * `NimBLEDevice::deleteAllBonds()` (after begin()).
 *
 * Threading: scan and report callbacks run in the NimBLE task; the connection setup runs in
 * loop() (HIDBridge::loop()), and events are queued by the bridge.
 *
 * Limitations: the first matching device that advertises is taken (use setNameFilter() if
 * several devices are around); vendor/product id are not read (DeviceAdded has 0000:0000);
 * devices that require a PIN or passkey cannot pair; only input reports are used (no
 * keyboard LED output to the device).
 */
class NimBLEHIDInput : public HIDInput, private NimBLEScanCallbacks, private NimBLEClientCallbacks {
 public:
  /// @param deviceName BLE name of this board (used only if NimBLE is not initialized yet)
  explicit NimBLEHIDInput(const char* deviceName = "TinyHID") : deviceName_(deviceName) {}

  /// Only connect to devices whose name contains `filter` (case sensitive, nullptr = any).
  /// Bonded devices that reconnect without a name in their advertisement are accepted anyway.
  void setNameFilter(const char* filter) { nameFilter_ = filter; }
  /// Also emit the report map (Descriptor events) and the original reports (Raw events).
  void setRawEvents(bool on) { raw_ = on; }

  /// Initializes NimBLE and starts scanning for devices.
  bool begin() override {
    if (!NimBLEDevice::isInitialized()) NimBLEDevice::init(deviceName_);
    NimBLEDevice::setSecurityAuth(true, false, true);
    NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
    NimBLEScan* scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(this, false);
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(100);
    startScan();
    return true;
  }

  /// Stops scanning and disconnects all devices.
  void end() override {
    NimBLEDevice::getScan()->stop();
    for (auto& s : slots_)
      if (s.client) s.client->disconnect();
  }

  /// Connects found devices and emits connect and disconnect events.
  void loop() override {
    if (pendingValid_) {
      pendingValid_ = false;
      connect(pending_, pendingName_);
    }
    for (uint8_t i = 0; i < THID_BLE_MAX_DEVICES; i++) {
      Slot& s = slots_[i];
      if (s.lost) {
        s.lost = false;
        s.connected = false;
        THID_LOGGER.info("ble-in: device %u disconnected", i);
        emit(HIDEvent::makeDeviceRemoved(i));
      }
    }
    if (!NimBLEDevice::getScan()->isScanning() && freeSlot() >= 0 && millis() - lastScan_ > 2000) startScan();
  }

  /// True while at least one device is connected.
  bool isConnected() const override {
    for (auto& s : slots_)
      if (s.connected) return true;
    return false;
  }
  /// Returns "ble-in".
  const char* name() const override { return "ble-in"; }

 private:
  /// One connected BLE HID device.
  struct Slot {
    NimBLEClient* client = nullptr;
    volatile bool connected = false;
    volatile bool lost = false;
    HIDReportParser parser;
  };
  const char* deviceName_;
  const char* nameFilter_ = nullptr;
  bool raw_ = false;
  Slot slots_[THID_BLE_MAX_DEVICES];
  NimBLEAddress pending_;
  char pendingName_[24] = {0};
  volatile bool pendingValid_ = false;
  uint32_t lastScan_ = 0;

  int freeSlot() const {
    for (int i = 0; i < THID_BLE_MAX_DEVICES; i++)
      if (!slots_[i].connected) return i;
    return -1;
  }

  void startScan() {
    lastScan_ = millis();
    NimBLEDevice::getScan()->start(0, false, true);  // until stopped
  }

  // NimBLEScanCallbacks (NimBLE task)
  void onResult(const NimBLEAdvertisedDevice* dev) override {
    if (pendingValid_) return;
    // HID service in the advertisement, or a HID appearance (0x03C0..0x03CF) for devices that omit it
    bool hid = dev->isAdvertisingService(NimBLEUUID((uint16_t)0x1812)) ||
               (dev->haveAppearance() && (dev->getAppearance() & 0xFFC0) == 0x03C0);
    // bonded devices often reconnect with directed advertising (no service, no name)
    bool bonded = dev->isConnectable() && NimBLEDevice::isBonded(dev->getAddress());
    if (!hid && !bonded) return;
    THID_LOGGER.debug("ble-in: found %s device %s '%s'", bonded ? "bonded" : "HID", dev->getAddress().toString().c_str(),
                     dev->getName().c_str());
    if (nameFilter_ && !bonded && dev->getName().find(nameFilter_) == std::string::npos) return;
    for (auto& s : slots_)
      if (s.connected && s.client && s.client->getPeerAddress() == dev->getAddress()) return;
    pending_ = dev->getAddress();
    strncpy(pendingName_, dev->getName().c_str(), sizeof(pendingName_) - 1);
    pendingValid_ = true;
    NimBLEDevice::getScan()->stop();
  }

  // NimBLEClientCallbacks (NimBLE task)
  void onDisconnect(NimBLEClient* client, int) override {
    for (auto& s : slots_)
      if (s.client == client && s.connected) s.lost = true;
  }

  void connect(const NimBLEAddress& addr, const char* devName) {
    int idx = freeSlot();
    if (idx < 0) return;
    Slot& s = slots_[idx];
    THID_LOGGER.info("ble-in: connecting to %s '%s'", addr.toString().c_str(), devName);
    if (!s.client) {
      s.client = NimBLEDevice::createClient();
      s.client->setClientCallbacks(this, false);
      s.client->setConnectTimeout(5000);
    }
    if (!s.client->connect(addr)) {
      THID_LOGGER.warning("ble-in: connect failed");
      return;
    }
    if (!s.client->secureConnection()) THID_LOGGER.warning("ble-in: pairing failed, trying without");
    NimBLERemoteService* hid = s.client->getService(NimBLEUUID((uint16_t)0x1812));
    if (!hid) {
      THID_LOGGER.warning("ble-in: no HID service");
      s.client->disconnect();
      return;
    }
    NimBLERemoteCharacteristic* mapChr = hid->getCharacteristic(NimBLEUUID((uint16_t)0x2A4B));
    NimBLEAttValue map;
    if (mapChr) map = mapChr->readValue();
    if (map.size() == 0 || !s.parser.parse(map.data(), map.size())) {
      THID_LOGGER.warning("ble-in: report map not usable (%u bytes)", (unsigned)map.size());
    }
    uint8_t dev = (uint8_t)idx;
    emit(HIDEvent::makeDeviceAdded(Transport::BLE, s.parser.kinds(), 0, 0, devName, dev));
    if (raw_ && map.size()) emitDescriptor(map.data(), map.size(), dev);

    int subscribed = 0;
    for (NimBLERemoteCharacteristic* c : hid->getCharacteristics(true)) {
      if (c->getUUID() != NimBLEUUID((uint16_t)0x2A4D) || !c->canNotify()) continue;
      uint8_t reportId = 0;
      NimBLERemoteDescriptor* ref = c->getDescriptor(NimBLEUUID((uint16_t)0x2908));
      if (ref) {
        NimBLEAttValue v = ref->readValue();
        if (v.size() >= 2) {
          if (v[1] != 1) continue;  // not an input report
          reportId = v[0];
        }
      }
      Slot* slot = &s;
      bool ok = c->subscribe(true, [this, slot, dev, reportId](NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
        onReport(*slot, dev, reportId, data, len);
      });
      if (ok) subscribed++;
    }
    s.connected = true;
    THID_LOGGER.info("ble-in: device %u connected, %d input reports", dev, subscribed);
  }

  // NimBLE task: BLE reports have no report id byte; it comes from the report reference.
  void onReport(Slot& s, uint8_t dev, uint8_t reportId, const uint8_t* data, size_t len) {
    if (raw_) emit(HIDEvent::makeRaw(reportId, data, len, dev));
    uint8_t buf[THID_RAW_MAX + 1];
    size_t n = 0;
    if (s.parser.usesReportIds()) buf[n++] = reportId;
    if (len > THID_RAW_MAX) len = THID_RAW_MAX;
    memcpy(buf + n, data, len);
    HIDEvent ev[4];
    int c = s.parser.decode(buf, n + len, ev, 4, dev);
    for (int i = 0; i < c; i++) emit(ev[i]);
  }
};

}  // namespace thid
