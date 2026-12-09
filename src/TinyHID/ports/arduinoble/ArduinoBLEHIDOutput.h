#pragma once
/**
 * @file ArduinoBLEHIDOutput.h
 * @brief BLE HID peripheral (keyboard/mouse/consumer/gamepad) with the ArduinoBLE library.
 *
 * Needs ArduinoBLE 2.x. For boards with ArduinoBLE support, e.g. the Nano 33 BLE.
 */
#include <ArduinoBLE.h>
#include <utility/HCI.h>

#include "../../core/Logger.h"
#include "../../core/ReportOutput.h"

#if defined(ARDUINO_ARCH_MBED)
#include "kvstore_global_api/kvstore_global_api.h"
#endif

namespace thid {

/**
 * @brief Where ArduinoBLEHIDOutput keeps the pairing keys between resets.
 *
 * ArduinoBLEHIDOutput saves and loads one block of bytes; implement this for boards
 * without a default storage and pass it to ArduinoBLEHIDOutput::setBondStorage().
 */
class BLEBondStorage {
 public:
  virtual ~BLEBondStorage() = default;
  /// Reads `len` bytes; returns false if nothing (or something of another size) is stored.
  virtual bool load(void* data, size_t len) = 0;
  /// Writes `len` bytes; returns true on success.
  virtual bool save(const void* data, size_t len) = 0;
};

#if defined(ARDUINO_ARCH_MBED)
/**
 * @brief BLEBondStorage in the internal flash with the Mbed KVStore (key "/kv/thid_bonds").
 *
 * The storage area lies behind the sketch: uploading a bigger sketch may erase the keys.
 */
class MbedKVBondStorage : public BLEBondStorage {
 public:
  /// Reads the keys from the KVStore.
  bool load(void* data, size_t len) override {
    size_t got = 0;
    return kv_get(kKey, data, len, &got) == 0 && got == len;
  }
  /// Writes the keys to the KVStore.
  bool save(const void* data, size_t len) override { return kv_set(kKey, data, len, 0) == 0; }

 private:
  static constexpr const char* kKey = "/kv/thid_bonds";
};
#endif

/**
 * @brief Advertises as a BLE HID device (HID over GATT) and sends the events as reports to the
 * connected host.
 *
 * Services: HID (0x1812), battery (0x180F) and device information (0x180A). The HID
 * characteristics need an encrypted connection, so the host pairs ("Just Works") on the first
 * connection. The keys of up to kMaxBonds hosts are kept; on Mbed boards in the internal flash
 * (MbedKVBondStorage), so the host reconnects after a reset without pairing again. Other boards
 * keep them in RAM unless a storage is set with setBondStorage(). Only one ArduinoBLEHIDOutput
 * can exist.
 */
class ArduinoBLEHIDOutput : public ReportOutput {
 public:
  /// Number of hosts whose keys are kept (the oldest is replaced).
  static constexpr int kMaxBonds = 4;

  /// BLE HID device that advertises as `name` with the selected descriptor parts.
  explicit ArduinoBLEHIDOutput(const char* name = "TinyHID", uint8_t parts = PartKeyboardMouse)
      : deviceName_(name) {
    setParts(parts);
    self_ = this;
  }

  /// USB vendor/product id reported in the PnP characteristic.
  void setVidPid(uint16_t vid, uint16_t pid) {
    vid_ = vid;
    pid_ = pid;
  }
  /// BLE appearance (default 0x03C0 generic HID, 0x03C1 keyboard, 0x03C2 mouse, 0x03C4 gamepad).
  void setAppearance(uint16_t a) { appearance_ = a; }

  /// Storage for the pairing keys (call before begin(); nullptr: RAM only).
  void setBondStorage(BLEBondStorage* storage) { storage_ = storage; }

  /// Forgets all paired hosts (also in the storage); they must pair again.
  void clearBonds() {
    memset(&bonds_, 0, sizeof(bonds_));
    bonds_.magic = kMagic;
    dirty_ = true;
  }

  /// Starts BLE, creates the services and starts advertising.
  bool begin() override {
    if (!BLE.begin()) {
      THID_LOGGER.error("ble-hid: BLE.begin() failed");
      return false;
    }
    loadBonds();
    BLE.setStoreLTK(storeLTK);
    BLE.setGetLTK(getLTK);
    BLE.setStoreIRK(storeIRK);
    BLE.setGetIRKs(getIRKs);
    BLE.setEventHandler(BLEConnected, onConnect);
    BLE.setEventHandler(BLEDisconnected, onDisconnect);
    BLE.setPairable(Pairable::YES);

    const uint16_t enc = BLEEncryption;
    // HID service
    descLen_ = descriptor(desc_, sizeof(desc_));
    hidInfo_ = new BLECharacteristic("2A4A", BLERead | enc, 4, true);
    reportMap_ = new BLECharacteristic("2A4B", BLERead | enc, (int)descLen_, true);
    controlPoint_ = new BLECharacteristic("2A4C", BLEWriteWithoutResponse | enc, 1, true);
    protocolMode_ = new BLECharacteristic("2A4E", BLERead | BLEWriteWithoutResponse | enc, 1, true);
    hid_.addCharacteristic(*hidInfo_);
    hid_.addCharacteristic(*reportMap_);
    hid_.addCharacteristic(*controlPoint_);
    hid_.addCharacteristic(*protocolMode_);
    for (uint8_t id = ReportKeyboard; id <= ReportGamepad; id++) {
      if (!(parts() & partOf(id))) continue;
      refs_[id][0] = id;
      refs_[id][1] = 1;  // input report
      inputs_[id] = new BLECharacteristic("2A4D", BLERead | BLENotify | enc, reportSize(id), true);
      inputs_[id]->addDescriptor(*new BLEDescriptor("2908", refs_[id], 2));
      hid_.addCharacteristic(*inputs_[id]);
    }
    if (parts() & PartKeyboard) {  // keyboard LEDs
      ledRef_[0] = ReportKeyboard;
      ledRef_[1] = 2;  // output report
      leds_ = new BLECharacteristic("2A4D", BLERead | BLEWrite | BLEWriteWithoutResponse | enc, 1, true);
      leds_->addDescriptor(*new BLEDescriptor("2908", ledRef_, 2));
      hid_.addCharacteristic(*leds_);
    }
    BLE.addService(hid_);
    const uint8_t info[4] = {0x11, 0x01, 0x00, 0x02};  // HID 1.11, country 0, normally connectable
    hidInfo_->writeValue(info, 4);
    reportMap_->writeValue(desc_, (int)descLen_);
    uint8_t mode = 1;  // report protocol
    protocolMode_->writeValue(&mode, 1);

    // battery service
    battery_ = new BLECharacteristic("2A19", BLERead | BLENotify, 1, true);
    batteryService_.addCharacteristic(*battery_);
    BLE.addService(batteryService_);
    uint8_t level = 100;
    battery_->writeValue(&level, 1);

    // device information service
    pnp_ = new BLECharacteristic("2A50", BLERead, 7, true);
    manufacturer_ = new BLECharacteristic("2A29", BLERead, "TinyHID");
    infoService_.addCharacteristic(*pnp_);
    infoService_.addCharacteristic(*manufacturer_);
    BLE.addService(infoService_);
    const uint8_t pnp[7] = {0x02, (uint8_t)vid_, (uint8_t)(vid_ >> 8), (uint8_t)pid_, (uint8_t)(pid_ >> 8), 0x00, 0x01};
    pnp_->writeValue(pnp, 7);

    BLE.setDeviceName(deviceName_);
    BLE.setLocalName(deviceName_);
    BLE.setAppearance(appearance_);
    BLE.setAdvertisedService(hid_);
    bool ok = BLE.advertise() != 0;
    THID_LOGGER.info("ble-hid: advertising as '%s'%s", deviceName_, ok ? "" : " failed");
    return ok;
  }

  /// Handles the BLE events.
  void loop() override {
    BLE.poll();
    // ArduinoBLE only stores the key when the host sends an identity address (BlueZ with a public
    // address does not): keep the key of the encrypted link for reconnections.
    if (connected_ && !keyChecked_ && BLE.paired()) {
      keyChecked_ = true;
      if (!find(peer_)) storeLTK(peer_, HCI.LTK);
    }
    if (dirty_) saveBonds();  // here and not in the BLE callbacks: writing flash takes time
  }

  /// True while a host is connected with an encrypted link.
  bool isConnected() const override { return connected_ && BLE.paired(); }
  /// Returns "ble-hid".
  const char* name() const override { return "ble-hid"; }

 protected:
  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    if (!connected_ || id > ReportGamepad || !inputs_[id]) return false;
    return inputs_[id]->writeValue(data, (int)len) != 0;
  }

 private:
  struct Bond {
    uint8_t used;
    uint8_t hasIrk;
    uint8_t address[6];
    uint8_t ltk[16];
    uint8_t irk[16];
  };
  /// The stored block: a format marker, the keys and the slot replaced next.
  struct Bonds {
    uint32_t magic;
    uint8_t next;
    Bond bond[kMaxBonds];
  };
  static constexpr uint32_t kMagic = 0x54484231;  // "THB1"

  inline static ArduinoBLEHIDOutput* self_ = nullptr;
  inline static Bonds bonds_ = {kMagic, 0, {}};
  inline static volatile bool dirty_ = false;
#if defined(ARDUINO_ARCH_MBED)
  inline static MbedKVBondStorage defaultStorage_;
  BLEBondStorage* storage_ = &defaultStorage_;
#else
  BLEBondStorage* storage_ = nullptr;
#endif

  const char* deviceName_;
  uint16_t vid_ = 0x1209, pid_ = 0x0003;
  uint16_t appearance_ = 0x03C0;
  BLEService hid_{"1812"};
  BLEService batteryService_{"180F"};
  BLEService infoService_{"180A"};
  BLECharacteristic* hidInfo_ = nullptr;
  BLECharacteristic* reportMap_ = nullptr;
  BLECharacteristic* controlPoint_ = nullptr;
  BLECharacteristic* protocolMode_ = nullptr;
  BLECharacteristic* inputs_[ReportGamepad + 1] = {};
  BLECharacteristic* leds_ = nullptr;
  BLECharacteristic* battery_ = nullptr;
  BLECharacteristic* pnp_ = nullptr;
  BLECharacteristic* manufacturer_ = nullptr;
  uint8_t refs_[ReportGamepad + 1][2] = {};
  uint8_t ledRef_[2] = {};
  uint8_t desc_[kMaxReportDescriptorSize];
  size_t descLen_ = 0;
  volatile bool connected_ = false;
  bool keyChecked_ = false;
  uint8_t peer_[6] = {};  // address of the connected host, as displayed (ArduinoBLE key order)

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
  static int reportSize(uint8_t id) {
    switch (id) {
      case ReportKeyboard: return KeyboardReportSize;
      case ReportMouse: return MouseReportSize;
      case ReportConsumer: return ConsumerReportSize;
      case ReportAbsMouse: return AbsMouseReportSize;
      default: return GamepadReportSize;
    }
  }

  static void onConnect(BLEDevice central) {
    if (self_) {
      // "aa:bb:cc:dd:ee:ff" -> {aa, bb, cc, dd, ee, ff}
      String a = central.address();
      for (int i = 0; i < 6; i++) self_->peer_[i] = (uint8_t)strtoul(a.c_str() + i * 3, nullptr, 16);
      self_->keyChecked_ = false;
      self_->connected_ = true;
    }
    THID_LOGGER.info("ble-hid: connected %s", central.address().c_str());
  }
  static void onDisconnect(BLEDevice central) {
    if (self_) self_->connected_ = false;
    THID_LOGGER.info("ble-hid: disconnected %s", central.address().c_str());
    BLE.advertise();
  }

  void loadBonds() {
    if (!storage_) return;
    Bonds b;
    if (storage_->load(&b, sizeof(b)) && b.magic == kMagic && b.next < kMaxBonds) {
      bonds_ = b;
      int n = 0;
      for (auto& x : bonds_.bond) n += x.used ? 1 : 0;
      THID_LOGGER.info("ble-hid: %d paired host(s) loaded", n);
    }
  }
  void saveBonds() {
    dirty_ = false;
    if (storage_ && !storage_->save(&bonds_, sizeof(bonds_))) THID_LOGGER.error("ble-hid: saving the keys failed");
  }

  static Bond* find(const uint8_t* address) {
    for (auto& b : bonds_.bond)
      if (b.used && memcmp(b.address, address, 6) == 0) return &b;
    return nullptr;
  }
  static Bond& slot(const uint8_t* address) {
    Bond* b = find(address);
    if (b) return *b;
    Bond& n = bonds_.bond[bonds_.next];
    bonds_.next = (uint8_t)((bonds_.next + 1) % kMaxBonds);
    n = Bond{};
    n.used = 1;
    memcpy(n.address, address, 6);
    return n;
  }
  static int storeLTK(uint8_t* address, uint8_t* ltk) {
    THID_LOGGER.debug("ble-hid: store key for %02x:%02x:%02x:%02x:%02x:%02x", address[0], address[1], address[2],
                      address[3], address[4], address[5]);
    memcpy(slot(address).ltk, ltk, 16);
    dirty_ = true;
    THID_LOGGER.info("ble-hid: paired");
    return 1;
  }
  static int getLTK(uint8_t* address, uint8_t* ltk) {
    Bond* b = find(address);
    THID_LOGGER.debug("ble-hid: key for %02x:%02x:%02x:%02x:%02x:%02x %s", address[0], address[1], address[2],
                      address[3], address[4], address[5], b ? "found" : "not found");
    if (!b) return 0;
    memcpy(ltk, b->ltk, 16);
    return 1;
  }
  static int storeIRK(uint8_t* address, uint8_t* irk) {
    Bond& b = slot(address);
    memcpy(b.irk, irk, 16);
    b.hasIrk = 1;
    dirty_ = true;
    return 1;
  }
  static int getIRKs(uint8_t* n, uint8_t** types, uint8_t*** addrs, uint8_t*** irks) {
    // ArduinoBLE frees the arrays after use
    int count = 0;
    for (auto& b : bonds_.bond)
      if (b.used && b.hasIrk) count++;
    *n = (uint8_t)count;
    *types = new uint8_t[count ? count : 1];
    *addrs = new uint8_t*[count ? count : 1];
    *irks = new uint8_t*[count ? count : 1];
    int i = 0;
    for (auto& b : bonds_.bond) {
      if (!(b.used && b.hasIrk)) continue;
      (*types)[i] = 0;
      (*addrs)[i] = new uint8_t[6];
      (*irks)[i] = new uint8_t[16];
      memcpy((*addrs)[i], b.address, 6);
      memcpy((*irks)[i], b.irk, 16);
      i++;
    }
    return 1;
  }
};

}  // namespace thid
