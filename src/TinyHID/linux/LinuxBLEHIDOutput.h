#pragma once
/**
 * @file LinuxBLEHIDOutput.h
 * @brief BLE HID peripheral (HID over GATT) on Linux with BlueZ over D-Bus.
 *
 * Needs libdbus-1 (`libdbus-1-dev`, link with `-ldbus-1`, see CMakeLists.txt option
 * THID_WITH_DBUS) and BlueZ 5.50 or newer. This header is not included by TinyHID.h.
 */
#include <dbus/dbus.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../core/Logger.h"
#include "../core/ReportOutput.h"

namespace thid {

/**
 * @brief Makes the Linux PC a BLE keyboard / mouse / consumer control / gamepad.
 *
 * Registers a GATT application with the HID service (0x1812), Battery and Device
 * Information services and an advertisement with BlueZ. Hosts (phones, PCs, an ESP32
 * with NimBLEHIDInput) connect and pair like with any BLE keyboard; the events written to
 * this output are then sent as notifications.
 *
 * No root needed: the default D-Bus policy of BlueZ allows every user to register GATT
 * applications. The adapter must be powered and pairable. Pairing is handled by the
 * pairing agent of the desktop; on a system without one (or to avoid confirmations)
 * call setPairingAgent(true): this registers an agent that accepts every pairing
 * request while the program runs ("Just Works", no PIN).
 *
 * Limitations: BlueZ adds its own GAP/GATT services; only one host at a time gets the
 * reports reliably; some hosts cache the services: remove the pairing on the host after
 * changing setParts().
 */
class LinuxBLEHIDOutput : public ReportOutput {
 public:
  /// Advertises as `deviceName` with the selected descriptor parts.
  explicit LinuxBLEHIDOutput(const char* deviceName = "TinyHID", uint8_t parts = PartKeyboardMouse)
      : name_(deviceName) {
    setParts(parts);
  }
  ~LinuxBLEHIDOutput() override { end(); }

  /// Bluetooth adapter (default "hci0").
  void setAdapter(const char* name) { adapter_ = std::string("/org/bluez/") + name; }
  /// USB vendor/product id reported in the PnP ID characteristic.
  void setVidPid(uint16_t vid, uint16_t pid) {
    vid_ = vid;
    pid_ = pid;
  }
  /// BLE appearance (default 0x03C0 generic HID, 0x03C1 keyboard, 0x03C2 mouse, 0x03C4 gamepad).
  void setAppearance(uint16_t a) { appearance_ = a; }
  /// Register a pairing agent that accepts all requests (default false: the desktop agent is used).
  void setPairingAgent(bool on) { agent_ = on; }
  /// Require an encrypted (paired) link for the report characteristics (default true, as HID hosts expect).
  void setEncryption(bool on) { encrypt_ = on; }

  /// Registers the GATT services and the advertisement with BlueZ.
  bool begin() override {
    buildObjects();
    if (conn_) return true;
    DBusError err;
    dbus_error_init(&err);
    conn_ = dbus_bus_get_private(DBUS_BUS_SYSTEM, &err);
    if (!conn_) {
      THID_LOGGER.error("ble-hid: no D-Bus system bus: %s", err.message ? err.message : "?");
      dbus_error_free(&err);
      return false;
    }
    dbus_connection_set_exit_on_disconnect(conn_, FALSE);
    static const DBusObjectPathVTable vtable = {nullptr, &LinuxBLEHIDOutput::onMessage, nullptr, nullptr,
                                                nullptr, nullptr};
    if (!dbus_connection_register_fallback(conn_, kRoot, &vtable, this)) {
      THID_LOGGER.error("ble-hid: cannot register D-Bus objects");
      return false;
    }
    if (!adapterPowered()) {
      THID_LOGGER.error("ble-hid: adapter %s not available or not powered (bluetoothctl power on)", adapter_.c_str());
      return false;
    }
    if (agent_) {
      callAsync("org.bluez.AgentManager1", "RegisterAgent", "/org/bluez", kAgent, "NoInputNoOutput");
      callAsync("org.bluez.AgentManager1", "RequestDefaultAgent", "/org/bluez", kAgent, nullptr);
    }
    callAsync("org.bluez.GattManager1", "RegisterApplication", adapter_.c_str(), kApp, nullptr, true);
    callAsync("org.bluez.LEAdvertisingManager1", "RegisterAdvertisement", adapter_.c_str(), kAdv, nullptr, true);
    THID_LOGGER.info("ble-hid: registering '%s' with BlueZ (%s)", name_.c_str(), adapter_.c_str());
    return true;
  }

  /// Disconnects the hosts and unregisters from BlueZ.
  void end() override {
    if (!conn_) return;
    // BlueZ keeps the connections when the application goes away; a host that stays connected
    // would not see the services of the next run, so disconnect the hosts we know about
    for (auto& h : hosts_) callAsync("org.bluez.Device1", "Disconnect", h.c_str(), nullptr, nullptr);
    if (!hosts_.empty()) {
      uint32_t start = millis();
      while (millis() - start < 500) {
        loop();
        delay(10);
      }
    }
    hosts_.clear();
    callAsync("org.bluez.LEAdvertisingManager1", "UnregisterAdvertisement", adapter_.c_str(), kAdv, nullptr, true);
    callAsync("org.bluez.GattManager1", "UnregisterApplication", adapter_.c_str(), kApp, nullptr, true);
    if (agent_) callAsync("org.bluez.AgentManager1", "UnregisterAgent", "/org/bluez", kAgent, nullptr);
    dbus_connection_flush(conn_);
    dbus_connection_close(conn_);
    dbus_connection_unref(conn_);
    conn_ = nullptr;
    registered_ = advertising_ = false;
  }

  /// Handles pending D-Bus messages.
  void loop() override {
    if (!conn_) return;
    dbus_connection_read_write(conn_, 0);
    while (dbus_connection_dispatch(conn_) == DBUS_DISPATCH_DATA_REMAINS) {
    }
  }

  /// True while a host has enabled notifications of an input report.
  bool isConnected() const override {
    for (auto& o : objects_)
      if (o.role == Role::InputReport && o.notifying) return true;
    return false;
  }
  /// Returns "linux-ble-hid".
  const char* name() const override { return "linux-ble-hid"; }
  /// GATT application and advertisement accepted by BlueZ.
  bool isRegistered() const { return registered_ && advertising_; }
  /// Keyboard LEDs written by the host (bit0 Num, bit1 Caps, bit2 Scroll).
  uint8_t keyboardLeds() const { return leds_; }

  /**
   * @brief Handles a D-Bus method call to one of the exported objects and returns the
   * reply (nullptr if the message is not for us). Public for tests; normally called by libdbus.
   */
  DBusMessage* handle(DBusMessage* msg) {
    if (objects_.empty()) buildObjects();
    const char* path = dbus_message_get_path(msg);
    const char* iface = dbus_message_get_interface(msg);
    const char* member = dbus_message_get_member(msg);
    if (!path || !member || dbus_message_get_type(msg) != DBUS_MESSAGE_TYPE_METHOD_CALL) return nullptr;
    std::string p = path, i = iface ? iface : "", m = member;

    if (i == "org.freedesktop.DBus.ObjectManager" && m == "GetManagedObjects") return managedObjects(msg, p);
    if (p == kAgent) return agentCall(msg, m);
    if (i == "org.freedesktop.DBus.Properties") return propertiesCall(msg, p, m);
    if (p == kAdv) {
      if (m == "Release") {
        advertising_ = false;
        THID_LOGGER.warning("ble-hid: advertisement released by BlueZ");
      }
      return dbus_message_new_method_return(msg);
    }
    Obj* o = find(p);
    if (!o) return dbus_message_new_error(msg, "org.freedesktop.DBus.Error.UnknownObject", path);
    if (m == "ReadValue") return readValue(msg, *o);
    if (m == "WriteValue") return writeValue(msg, *o);
    if (m == "StartNotify" || m == "StopNotify") {
      o->notifying = m == "StartNotify";
      THID_LOGGER.info("ble-hid: host %s notifications of %s", o->notifying ? "enabled" : "disabled", path);
      if (o->notifying && o->role == Role::InputReport && o->reportId == firstInputId()) releaseAll();
      return dbus_message_new_method_return(msg);
    }
    return dbus_message_new_error(msg, "org.bluez.Error.NotSupported", member);
  }

  /// Signals sent without a bus connection (tests): PropertiesChanged messages. Caller unrefs.
  std::vector<DBusMessage*> takeSignals() {
    std::vector<DBusMessage*> r;
    r.swap(signals_);
    return r;
  }

 protected:
  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    Obj* o = inputReport(id);
    if (!o) return false;
    o->value.assign(data, data + len);
    if (!o->notifying) return false;
    DBusMessage* sig = dbus_message_new_signal(o->path.c_str(), "org.freedesktop.DBus.Properties", "PropertiesChanged");
    DBusMessageIter it, dict, entry, var;
    dbus_message_iter_init_append(sig, &it);
    const char* ci = kChrIface;
    dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &ci);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &dict);
    dbus_message_iter_open_container(&dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    const char* key = "Value";
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, "ay", &var);
    appendBytes(&var, o->value);
    dbus_message_iter_close_container(&entry, &var);
    dbus_message_iter_close_container(&dict, &entry);
    dbus_message_iter_close_container(&it, &dict);
    DBusMessageIter inval;
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "s", &inval);
    dbus_message_iter_close_container(&it, &inval);
    if (!conn_) {
      signals_.push_back(sig);
      return true;
    }
    bool ok = dbus_connection_send(conn_, sig, nullptr);
    dbus_message_unref(sig);
    dbus_connection_flush(conn_);
    return ok;
  }

 private:
  static constexpr const char* kRoot = "/org/thid";
  static constexpr const char* kApp = "/org/thid/app";
  static constexpr const char* kAdv = "/org/thid/adv";
  static constexpr const char* kAgent = "/org/thid/agent";
  static constexpr const char* kSvcIface = "org.bluez.GattService1";
  static constexpr const char* kChrIface = "org.bluez.GattCharacteristic1";
  static constexpr const char* kDscIface = "org.bluez.GattDescriptor1";

  /// Kind of a registered GATT object.
  enum class Kind : uint8_t { Service, Characteristic, Descriptor };
  /// HID function of a characteristic, decides how reads and writes are handled.
  enum class Role : uint8_t { None, InputReport, OutputReport, ProtocolMode, ControlPoint };
  /// A GATT service, characteristic or descriptor exported to BlueZ over D-Bus.
  struct Obj {
    std::string path;
    Kind kind;
    std::string uuid;
    std::string parent;
    std::vector<std::string> flags;
    std::vector<uint8_t> value;
    Role role = Role::None;
    uint8_t reportId = 0;
    bool notifying = false;
  };

  std::string name_;
  std::string adapter_ = "/org/bluez/hci0";
  uint16_t vid_ = 0x1209, pid_ = 0x0003, appearance_ = 0x03C0;
  bool agent_ = false, encrypt_ = true;
  DBusConnection* conn_ = nullptr;
  std::vector<Obj> objects_;
  std::vector<DBusMessage*> signals_;
  std::vector<std::string> hosts_;  // BlueZ device paths of hosts that accessed the services
  bool registered_ = false, advertising_ = false;
  uint8_t leds_ = 0;

  static std::string uuid16(uint16_t u) {
    char b[40];
    snprintf(b, sizeof(b), "%08x-0000-1000-8000-00805f9b34fb", u);
    return b;
  }

  Obj* find(const std::string& path) {
    for (auto& o : objects_)
      if (o.path == path) return &o;
    return nullptr;
  }
  Obj* inputReport(uint8_t id) {
    for (auto& o : objects_)
      if (o.role == Role::InputReport && o.reportId == id) return &o;
    return nullptr;
  }
  uint8_t firstInputId() const {
    for (auto& o : objects_)
      if (o.role == Role::InputReport) return o.reportId;
    return 0;
  }

  void buildObjects() {
    objects_.clear();
    std::string rd = encrypt_ ? "encrypt-read" : "read";
    std::string wr = encrypt_ ? "encrypt-write" : "write";
    auto svc = [&](int n, uint16_t uuid) {
      std::string p = std::string(kApp) + "/service" + std::to_string(n);
      objects_.push_back(Obj{p, Kind::Service, uuid16(uuid), "", {}, {}});
      return p;
    };
    int chrNo = 0;
    auto chr = [&](const std::string& s, uint16_t uuid, std::vector<std::string> flags, std::vector<uint8_t> v,
                   Role role = Role::None, uint8_t id = 0) {
      std::string p = s + "/char" + std::to_string(chrNo++);
      Obj o{p, Kind::Characteristic, uuid16(uuid), s, flags, v};
      o.role = role;
      o.reportId = id;
      objects_.push_back(o);
      return p;
    };
    auto dsc = [&](const std::string& c, uint16_t uuid, std::vector<uint8_t> v) {
      objects_.push_back(Obj{c + "/desc0", Kind::Descriptor, uuid16(uuid), c, {"read"}, v});
    };

    std::string hid = svc(0, 0x1812);
    std::vector<uint8_t> map(descriptorSize());
    map.resize(descriptor(map.data(), map.size()));
    chr(hid, 0x2A4A, {"read"}, {0x11, 0x01, 0x00, 0x02});  // HID Information: 1.11, normally connectable
    chr(hid, 0x2A4B, {rd}, map);                           // Report Map
    chr(hid, 0x2A4C, {"write-without-response"}, {0}, Role::ControlPoint);
    chr(hid, 0x2A4E, {"read", "write-without-response"}, {0x01}, Role::ProtocolMode);  // report protocol
    for (uint8_t id = ReportKeyboard; id <= ReportGamepad; id++) {
      if (!(parts() & partOf(id))) continue;
      std::string c = chr(hid, 0x2A4D, {rd, "notify"}, std::vector<uint8_t>(reportSize(id), 0), Role::InputReport, id);
      dsc(c, 0x2908, {id, 0x01});  // report reference: input
    }
    if (parts() & PartKeyboard) {
      std::string c = chr(hid, 0x2A4D, {rd, wr, "write-without-response"}, {0}, Role::OutputReport, ReportKeyboard);
      dsc(c, 0x2908, {ReportKeyboard, 0x02});  // report reference: output (LEDs)
    }
    std::string bat = svc(1, 0x180F);
    chr(bat, 0x2A19, {"read", "notify"}, {100});
    std::string dis = svc(2, 0x180A);
    chr(dis, 0x2A50, {"read"},
        {0x02, (uint8_t)vid_, (uint8_t)(vid_ >> 8), (uint8_t)pid_, (uint8_t)(pid_ >> 8), 0x00, 0x01});  // PnP ID
  }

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
  static size_t reportSize(uint8_t id) {
    switch (id) {
      case ReportKeyboard: return KeyboardReportSize;
      case ReportMouse: return MouseReportSize;
      case ReportConsumer: return ConsumerReportSize;
      case ReportAbsMouse: return AbsMouseReportSize;
      default: return GamepadReportSize;
    }
  }

  // ---- D-Bus encoding helpers

  static void appendBytes(DBusMessageIter* it, const std::vector<uint8_t>& v) {
    DBusMessageIter a;
    dbus_message_iter_open_container(it, DBUS_TYPE_ARRAY, "y", &a);
    const uint8_t* p = v.data();
    dbus_message_iter_append_fixed_array(&a, DBUS_TYPE_BYTE, &p, (int)v.size());
    dbus_message_iter_close_container(it, &a);
  }
  static void appendStrings(DBusMessageIter* it, const std::vector<std::string>& v) {
    DBusMessageIter a;
    dbus_message_iter_open_container(it, DBUS_TYPE_ARRAY, "s", &a);
    for (auto& s : v) {
      const char* c = s.c_str();
      dbus_message_iter_append_basic(&a, DBUS_TYPE_STRING, &c);
    }
    dbus_message_iter_close_container(it, &a);
  }
  /// Appends one {sv} entry; `sig` is the variant signature, `fill` writes the value.
  template <typename F>
  static void entry(DBusMessageIter* dict, const char* key, const char* sig, F fill) {
    DBusMessageIter e, v;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, sig, &v);
    fill(&v);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(dict, &e);
  }
  static void basic(DBusMessageIter* it, int type, const void* v) { dbus_message_iter_append_basic(it, type, v); }

  const char* ifaceOf(const Obj& o) const {
    return o.kind == Kind::Service ? kSvcIface : (o.kind == Kind::Characteristic ? kChrIface : kDscIface);
  }

  /// Writes the a{sv} properties of an object.
  void appendProps(DBusMessageIter* dict, const Obj& o) {
    const char* uuid = o.uuid.c_str();
    entry(dict, "UUID", "s", [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_STRING, &uuid); });
    if (o.kind == Kind::Service) {
      dbus_bool_t primary = TRUE;
      entry(dict, "Primary", "b", [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_BOOLEAN, &primary); });
      return;
    }
    const char* parent = o.parent.c_str();
    entry(dict, o.kind == Kind::Characteristic ? "Service" : "Characteristic", "o",
          [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_OBJECT_PATH, &parent); });
    entry(dict, "Flags", "as", [&](DBusMessageIter* v) { appendStrings(v, o.flags); });
    if (o.kind == Kind::Characteristic && o.role == Role::InputReport) {
      dbus_bool_t n = o.notifying;
      entry(dict, "Notifying", "b", [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_BOOLEAN, &n); });
    }
  }

  void appendAdvProps(DBusMessageIter* dict) {
    const char* type = "peripheral";
    entry(dict, "Type", "s", [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_STRING, &type); });
    entry(dict, "ServiceUUIDs", "as", [&](DBusMessageIter* v) { appendStrings(v, {uuid16(0x1812)}); });
    const char* n = name_.c_str();
    entry(dict, "LocalName", "s", [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_STRING, &n); });
    uint16_t app = appearance_;
    entry(dict, "Appearance", "q", [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_UINT16, &app); });
    dbus_bool_t disc = TRUE;
    entry(dict, "Discoverable", "b", [&](DBusMessageIter* v) { basic(v, DBUS_TYPE_BOOLEAN, &disc); });
  }

  // ---- method handlers

  DBusMessage* managedObjects(DBusMessage* msg, const std::string& root) {
    DBusMessage* r = dbus_message_new_method_return(msg);
    DBusMessageIter it, objs;
    dbus_message_iter_init_append(r, &it);
    dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{oa{sa{sv}}}", &objs);
    auto addObject = [&](const char* path, const char* iface, auto fillProps) {
      DBusMessageIter e, ifaces, ie, props;
      dbus_message_iter_open_container(&objs, DBUS_TYPE_DICT_ENTRY, nullptr, &e);
      dbus_message_iter_append_basic(&e, DBUS_TYPE_OBJECT_PATH, &path);
      dbus_message_iter_open_container(&e, DBUS_TYPE_ARRAY, "{sa{sv}}", &ifaces);
      dbus_message_iter_open_container(&ifaces, DBUS_TYPE_DICT_ENTRY, nullptr, &ie);
      dbus_message_iter_append_basic(&ie, DBUS_TYPE_STRING, &iface);
      dbus_message_iter_open_container(&ie, DBUS_TYPE_ARRAY, "{sv}", &props);
      fillProps(&props);
      dbus_message_iter_close_container(&ie, &props);
      dbus_message_iter_close_container(&ifaces, &ie);
      dbus_message_iter_close_container(&e, &ifaces);
      dbus_message_iter_close_container(&objs, &e);
    };
    if (root == kAdv) {
      addObject(kAdv, "org.bluez.LEAdvertisement1", [&](DBusMessageIter* d) { appendAdvProps(d); });
    } else if (root == kApp || root == "/" || root == kRoot) {
      for (auto& o : objects_)
        addObject(o.path.c_str(), ifaceOf(o), [&](DBusMessageIter* d) { appendProps(d, o); });
    }
    dbus_message_iter_close_container(&it, &objs);
    return r;
  }

  DBusMessage* propertiesCall(DBusMessage* msg, const std::string& path, const std::string& m) {
    const char* iface = nullptr;
    const char* prop = nullptr;
    dbus_message_get_args(msg, nullptr, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &prop, DBUS_TYPE_INVALID);
    Obj* o = find(path);
    bool adv = path == kAdv;
    if (!o && !adv) return dbus_message_new_error(msg, "org.freedesktop.DBus.Error.UnknownObject", path.c_str());
    if (m == "GetAll" || m == "Get") {
      // build all properties, then pick one for Get
      DBusMessage* all = dbus_message_new_method_return(msg);
      DBusMessageIter it, dict;
      dbus_message_iter_init_append(all, &it);
      dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &dict);
      if (adv) appendAdvProps(&dict);
      else appendProps(&dict, *o);
      dbus_message_iter_close_container(&it, &dict);
      if (m == "GetAll") return all;
      DBusMessage* r = pickProperty(msg, all, prop ? prop : "");
      dbus_message_unref(all);
      return r;
    }
    return dbus_message_new_error(msg, "org.freedesktop.DBus.Error.PropertyReadOnly", "read only");
  }

  static DBusMessage* pickProperty(DBusMessage* call, DBusMessage* all, const std::string& prop) {
    DBusMessageIter it, dict;
    dbus_message_iter_init(all, &it);
    dbus_message_iter_recurse(&it, &dict);
    while (dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_DICT_ENTRY) {
      DBusMessageIter e;
      dbus_message_iter_recurse(&dict, &e);
      const char* key;
      dbus_message_iter_get_basic(&e, &key);
      dbus_message_iter_next(&e);
      if (prop == key) {
        DBusMessage* r = dbus_message_new_method_return(call);
        DBusMessageIter out;
        dbus_message_iter_init_append(r, &out);
        copyIter(&e, &out);
        return r;
      }
      dbus_message_iter_next(&dict);
    }
    return dbus_message_new_error(call, "org.freedesktop.DBus.Error.InvalidArgs", prop.c_str());
  }

  /// Deep copy of one value (used for Properties.Get).
  static void copyIter(DBusMessageIter* from, DBusMessageIter* to) {
    int type = dbus_message_iter_get_arg_type(from);
    if (dbus_type_is_basic(type)) {
      DBusBasicValue v;
      dbus_message_iter_get_basic(from, &v);
      dbus_message_iter_append_basic(to, type, &v);
      return;
    }
    DBusMessageIter sub, out;
    dbus_message_iter_recurse(from, &sub);
    char* sig = type == DBUS_TYPE_DICT_ENTRY || type == DBUS_TYPE_STRUCT ? nullptr : dbus_message_iter_get_signature(&sub);
    dbus_message_iter_open_container(to, type, sig, &out);
    if (sig) dbus_free(sig);
    while (dbus_message_iter_get_arg_type(&sub) != DBUS_TYPE_INVALID) {
      copyIter(&sub, &out);
      dbus_message_iter_next(&sub);
    }
    dbus_message_iter_close_container(to, &out);
  }

  /// Reads "offset" (and remembers "device") from the a{sv} options of ReadValue/WriteValue.
  uint32_t optionOffset(DBusMessageIter* opts) {
    uint32_t offset = 0;
    if (dbus_message_iter_get_arg_type(opts) != DBUS_TYPE_ARRAY) return 0;
    DBusMessageIter dict;
    dbus_message_iter_recurse(opts, &dict);
    while (dbus_message_iter_get_arg_type(&dict) == DBUS_TYPE_DICT_ENTRY) {
      DBusMessageIter e, v;
      dbus_message_iter_recurse(&dict, &e);
      const char* key;
      dbus_message_iter_get_basic(&e, &key);
      dbus_message_iter_next(&e);
      dbus_message_iter_recurse(&e, &v);
      if (!strcmp(key, "device") && dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_OBJECT_PATH) {
        const char* dev;
        dbus_message_iter_get_basic(&v, &dev);
        if (std::find(hosts_.begin(), hosts_.end(), dev) == hosts_.end()) {
          hosts_.push_back(dev);
          THID_LOGGER.info("ble-hid: host %s", dev);
        }
      }
      if (!strcmp(key, "offset")) {
        int t = dbus_message_iter_get_arg_type(&v);
        if (t == DBUS_TYPE_UINT16) {
          uint16_t o;
          dbus_message_iter_get_basic(&v, &o);
          offset = o;
        } else if (t == DBUS_TYPE_UINT32) {
          dbus_message_iter_get_basic(&v, &offset);
        }
      }
      dbus_message_iter_next(&dict);
    }
    return offset;
  }

  DBusMessage* readValue(DBusMessage* msg, Obj& o) {
    DBusMessageIter it;
    uint32_t offset = 0;
    if (dbus_message_iter_init(msg, &it)) offset = optionOffset(&it);
    if (offset > o.value.size()) return dbus_message_new_error(msg, "org.bluez.Error.InvalidOffset", "offset");
    DBusMessage* r = dbus_message_new_method_return(msg);
    DBusMessageIter out;
    dbus_message_iter_init_append(r, &out);
    appendBytes(&out, std::vector<uint8_t>(o.value.begin() + offset, o.value.end()));
    return r;
  }

  DBusMessage* writeValue(DBusMessage* msg, Obj& o) {
    DBusMessageIter it, arr;
    if (!dbus_message_iter_init(msg, &it) || dbus_message_iter_get_arg_type(&it) != DBUS_TYPE_ARRAY)
      return dbus_message_new_error(msg, "org.bluez.Error.InvalidArguments", "value");
    dbus_message_iter_recurse(&it, &arr);
    const uint8_t* data = nullptr;
    int n = 0;
    dbus_message_iter_get_fixed_array(&arr, &data, &n);
    std::vector<uint8_t> v(data, data + n);
    if (dbus_message_iter_next(&it)) optionOffset(&it);
    switch (o.role) {
      case Role::OutputReport:
        if (!v.empty()) {
          leds_ = v[0] & 0x07;
          THID_LOGGER.debug("ble-hid: keyboard LEDs %02x", leds_);
        }
        o.value = v;
        break;
      case Role::ProtocolMode:
      case Role::ControlPoint:
        o.value = v;
        break;
      default:
        return dbus_message_new_error(msg, "org.bluez.Error.NotPermitted", "read only");
    }
    return dbus_message_new_method_return(msg);
  }

  DBusMessage* agentCall(DBusMessage* msg, const std::string& m) {
    // NoInputNoOutput agent: accept everything ("Just Works")
    THID_LOGGER.info("ble-hid: pairing agent %s", m.c_str());
    if (m == "RequestPinCode") {
      DBusMessage* r = dbus_message_new_method_return(msg);
      const char* pin = "0000";
      dbus_message_append_args(r, DBUS_TYPE_STRING, &pin, DBUS_TYPE_INVALID);
      return r;
    }
    if (m == "RequestPasskey") {
      DBusMessage* r = dbus_message_new_method_return(msg);
      uint32_t key = 0;
      dbus_message_append_args(r, DBUS_TYPE_UINT32, &key, DBUS_TYPE_INVALID);
      return r;
    }
    return dbus_message_new_method_return(msg);
  }

  // ---- BlueZ calls

  bool adapterPowered() {
    DBusMessage* m = dbus_message_new_method_call("org.bluez", adapter_.c_str(), "org.freedesktop.DBus.Properties", "Get");
    const char* iface = "org.bluez.Adapter1";
    const char* prop = "Powered";
    dbus_message_append_args(m, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &prop, DBUS_TYPE_INVALID);
    DBusError err;
    dbus_error_init(&err);
    DBusMessage* r = dbus_connection_send_with_reply_and_block(conn_, m, 3000, &err);
    dbus_message_unref(m);
    if (!r) {
      THID_LOGGER.error("ble-hid: %s", err.message ? err.message : "BlueZ not running?");
      dbus_error_free(&err);
      return false;
    }
    bool powered = false;
    DBusMessageIter it, v;
    if (dbus_message_iter_init(r, &it) && dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT) {
      dbus_message_iter_recurse(&it, &v);
      dbus_bool_t b = FALSE;
      if (dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_BOOLEAN) dbus_message_iter_get_basic(&v, &b);
      powered = b;
    }
    dbus_message_unref(r);
    return powered;
  }

  /// Context of an asynchronous BlueZ call, passed to onReply().
  struct Pending {
    LinuxBLEHIDOutput* self;
    std::string what;
  };

  /// Calls a BlueZ method without blocking (BlueZ calls back into us before it replies).
  void callAsync(const char* iface, const char* method, const char* target, const char* objPath, const char* str,
                 bool optionsDict = false) {
    DBusMessage* m = dbus_message_new_method_call("org.bluez", target, iface, method);
    DBusMessageIter it;
    dbus_message_iter_init_append(m, &it);
    if (objPath) dbus_message_iter_append_basic(&it, DBUS_TYPE_OBJECT_PATH, &objPath);
    if (str) dbus_message_iter_append_basic(&it, DBUS_TYPE_STRING, &str);
    if (optionsDict) {
      DBusMessageIter d;
      dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &d);
      dbus_message_iter_close_container(&it, &d);
    }
    DBusPendingCall* pc = nullptr;
    if (dbus_connection_send_with_reply(conn_, m, &pc, 10000) && pc) {
      dbus_pending_call_set_notify(pc, &LinuxBLEHIDOutput::onReply, new Pending{this, method},
                                   [](void* p) { delete (Pending*)p; });
      dbus_pending_call_unref(pc);
    }
    dbus_message_unref(m);
  }

  static void onReply(DBusPendingCall* pc, void* data) {
    Pending* p = (Pending*)data;
    DBusMessage* r = dbus_pending_call_steal_reply(pc);
    if (!r) return;
    if (dbus_message_get_type(r) == DBUS_MESSAGE_TYPE_ERROR) {
      const char* text = "";
      dbus_message_get_args(r, nullptr, DBUS_TYPE_STRING, &text, DBUS_TYPE_INVALID);
      THID_LOGGER.error("ble-hid: %s failed: %s %s", p->what.c_str(), dbus_message_get_error_name(r), text);
    } else {
      if (p->what == "RegisterApplication") p->self->registered_ = true;
      if (p->what == "RegisterAdvertisement") {
        p->self->advertising_ = true;
        THID_LOGGER.info("ble-hid: advertising as '%s'", p->self->name_.c_str());
      }
      THID_LOGGER.debug("ble-hid: %s ok", p->what.c_str());
    }
    dbus_message_unref(r);
  }

  static DBusHandlerResult onMessage(DBusConnection* c, DBusMessage* msg, void* data) {
    DBusMessage* r = ((LinuxBLEHIDOutput*)data)->handle(msg);
    if (!r) return DBUS_HANDLER_RESULT_NOT_YET_HANDLED;
    dbus_connection_send(c, r, nullptr);
    dbus_message_unref(r);
    return DBUS_HANDLER_RESULT_HANDLED;
  }
};

}  // namespace thid
