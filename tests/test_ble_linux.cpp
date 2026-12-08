// LinuxBLEHIDOutput: the GATT objects and method calls as BlueZ sees them (no BlueZ needed).
#include "TestSupport.h"
#include "TinyHID/linux/LinuxBLEHIDOutput.h"

static DBusMessage* call(const char* path, const char* iface, const char* member) {
  static uint32_t serial = 1;
  DBusMessage* m = dbus_message_new_method_call("org.bluez", path, iface, member);
  dbus_message_set_serial(m, serial++);  // set by the bus normally; replies need it
  return m;
}

static void appendOptions(DBusMessage* m, int offset) {
  DBusMessageIter it, dict;
  dbus_message_iter_init_append(m, &it);
  dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &dict);
  if (offset >= 0) {
    DBusMessageIter e, v;
    const char* key = "offset";
    uint16_t off = (uint16_t)offset;
    dbus_message_iter_open_container(&dict, DBUS_TYPE_DICT_ENTRY, nullptr, &e);
    dbus_message_iter_append_basic(&e, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&e, DBUS_TYPE_VARIANT, "q", &v);
    dbus_message_iter_append_basic(&v, DBUS_TYPE_UINT16, &off);
    dbus_message_iter_close_container(&e, &v);
    dbus_message_iter_close_container(&dict, &e);
  }
  dbus_message_iter_close_container(&it, &dict);
}

static std::vector<uint8_t> bytesOf(DBusMessageIter* it) {
  DBusMessageIter a;
  dbus_message_iter_recurse(it, &a);
  const uint8_t* d = nullptr;
  int n = 0;
  dbus_message_iter_get_fixed_array(&a, &d, &n);
  return std::vector<uint8_t>(d, d + n);
}

struct GattObject {
  std::string path, iface, uuid, parent;
  std::vector<std::string> flags;
};

/// Parses a GetManagedObjects reply.
static std::vector<GattObject> parseObjects(DBusMessage* r) {
  std::vector<GattObject> out;
  DBusMessageIter it, objs;
  dbus_message_iter_init(r, &it);
  dbus_message_iter_recurse(&it, &objs);
  while (dbus_message_iter_get_arg_type(&objs) == DBUS_TYPE_DICT_ENTRY) {
    DBusMessageIter e, ifaces;
    dbus_message_iter_recurse(&objs, &e);
    GattObject o;
    const char* path;
    dbus_message_iter_get_basic(&e, &path);
    o.path = path;
    dbus_message_iter_next(&e);
    dbus_message_iter_recurse(&e, &ifaces);
    DBusMessageIter ie, props;
    dbus_message_iter_recurse(&ifaces, &ie);
    const char* iface;
    dbus_message_iter_get_basic(&ie, &iface);
    o.iface = iface;
    dbus_message_iter_next(&ie);
    dbus_message_iter_recurse(&ie, &props);
    while (dbus_message_iter_get_arg_type(&props) == DBUS_TYPE_DICT_ENTRY) {
      DBusMessageIter pe, v;
      dbus_message_iter_recurse(&props, &pe);
      const char* key;
      dbus_message_iter_get_basic(&pe, &key);
      dbus_message_iter_next(&pe);
      dbus_message_iter_recurse(&pe, &v);
      std::string k = key;
      if (k == "UUID" || k == "Service" || k == "Characteristic") {
        const char* s;
        dbus_message_iter_get_basic(&v, &s);
        (k == "UUID" ? o.uuid : o.parent) = s;
      } else if (k == "Flags") {
        DBusMessageIter a;
        dbus_message_iter_recurse(&v, &a);
        while (dbus_message_iter_get_arg_type(&a) == DBUS_TYPE_STRING) {
          const char* s;
          dbus_message_iter_get_basic(&a, &s);
          o.flags.push_back(s);
          dbus_message_iter_next(&a);
        }
      }
      dbus_message_iter_next(&props);
    }
    out.push_back(o);
    dbus_message_iter_next(&objs);
  }
  return out;
}

static const GattObject* findReport(const std::vector<GattObject>& objs, LinuxBLEHIDOutput& ble, uint8_t id,
                                    uint8_t type) {
  for (auto& o : objs) {
    if (o.iface != "org.bluez.GattDescriptor1" || o.uuid.rfind("00002908", 0) != 0) continue;
    DBusMessage* m = call(o.path.c_str(), "org.bluez.GattDescriptor1", "ReadValue");
    appendOptions(m, -1);
    DBusMessage* r = ble.handle(m);
    DBusMessageIter it;
    dbus_message_iter_init(r, &it);
    auto v = bytesOf(&it);
    dbus_message_unref(m);
    dbus_message_unref(r);
    if (v.size() == 2 && v[0] == id && v[1] == type)
      for (auto& c : objs)
        if (c.path == o.parent) return &c;
  }
  return nullptr;
}

TEST(gatt_objects) {
  LinuxBLEHIDOutput ble("THID", PartKeyboardMouse);
  DBusMessage* m = call("/org/thid/app", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
  DBusMessage* r = ble.handle(m);
  CHECK(r != nullptr);
  auto objs = parseObjects(r);
  dbus_message_unref(m);
  dbus_message_unref(r);
  int services = 0, reports = 0;
  bool reportMap = false;
  for (auto& o : objs) {
    if (o.iface == "org.bluez.GattService1") services++;
    if (o.uuid.rfind("00002a4d", 0) == 0) reports++;
    if (o.uuid.rfind("00002a4b", 0) == 0) {
      reportMap = true;
      CHECK(o.flags.size() == 1 && o.flags[0] == "encrypt-read");
    }
    if (o.iface != "org.bluez.GattService1") CHECK(!o.parent.empty());
  }
  CHECK_EQ(services, 3);
  CHECK_EQ(reports, 4);  // keyboard, mouse, consumer input + keyboard LED output
  CHECK(reportMap);
  CHECK(findReport(objs, ble, ReportKeyboard, 1) != nullptr);
  CHECK(findReport(objs, ble, ReportKeyboard, 2) != nullptr);
  CHECK(findReport(objs, ble, ReportGamepad, 1) == nullptr);

  // advertisement
  m = call("/org/thid/adv", "org.freedesktop.DBus.Properties", "GetAll");
  const char* iface = "org.bluez.LEAdvertisement1";
  dbus_message_append_args(m, DBUS_TYPE_STRING, &iface, DBUS_TYPE_INVALID);
  r = ble.handle(m);
  CHECK(r && dbus_message_get_type(r) == DBUS_MESSAGE_TYPE_METHOD_RETURN);
  CHECK(!strcmp(dbus_message_get_signature(r), "a{sv}"));
  dbus_message_unref(m);
  dbus_message_unref(r);

  // Properties.Get of a single value
  m = call("/org/thid/adv", "org.freedesktop.DBus.Properties", "Get");
  const char* prop = "LocalName";
  dbus_message_append_args(m, DBUS_TYPE_STRING, &iface, DBUS_TYPE_STRING, &prop, DBUS_TYPE_INVALID);
  r = ble.handle(m);
  CHECK(!strcmp(dbus_message_get_signature(r), "v"));
  dbus_message_unref(m);
  dbus_message_unref(r);
}

TEST(report_map_long_read) {
  LinuxBLEHIDOutput ble("THID", PartKeyboardMouse);
  DBusMessage* m = call("/org/thid/app", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
  DBusMessage* r = ble.handle(m);
  auto objs = parseObjects(r);
  dbus_message_unref(m);
  dbus_message_unref(r);
  std::string mapPath;
  for (auto& o : objs)
    if (o.uuid.rfind("00002a4b", 0) == 0) mapPath = o.path;
  uint8_t expect[kMaxReportDescriptorSize];
  size_t n = buildReportDescriptor(expect, sizeof(expect), PartKeyboardMouse);
  std::vector<uint8_t> got;
  while (got.size() < n) {  // like BlueZ: read blobs at increasing offsets
    m = call(mapPath.c_str(), "org.bluez.GattCharacteristic1", "ReadValue");
    appendOptions(m, (int)got.size());
    r = ble.handle(m);
    DBusMessageIter it;
    dbus_message_iter_init(r, &it);
    auto part = bytesOf(&it);
    dbus_message_unref(m);
    dbus_message_unref(r);
    if (part.empty()) break;
    if (part.size() > 22) part.resize(22);  // small MTU
    got.insert(got.end(), part.begin(), part.end());
  }
  CHECK_EQ(got.size(), n);
  CHECK(memcmp(got.data(), expect, n) == 0);
}

TEST(notifications_and_leds) {
  LinuxBLEHIDOutput ble("THID", PartKeyboardMouse);
  DBusMessage* m = call("/org/thid/app", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects");
  DBusMessage* r = ble.handle(m);
  auto objs = parseObjects(r);
  dbus_message_unref(m);
  dbus_message_unref(r);
  const GattObject* kb = findReport(objs, ble, ReportKeyboard, 1);
  const GattObject* led = findReport(objs, ble, ReportKeyboard, 2);
  CHECK(kb && led);
  if (!kb || !led) return;

  uint8_t keys[6] = {0x04, 0, 0, 0, 0, 0};
  CHECK(!ble.isConnected());
  CHECK(!ble.write(HIDEvent::makeKeyboard(0, keys)));  // nobody subscribed

  m = call(kb->path.c_str(), "org.bluez.GattCharacteristic1", "StartNotify");
  r = ble.handle(m);
  CHECK_EQ(dbus_message_get_type(r), DBUS_MESSAGE_TYPE_METHOD_RETURN);
  dbus_message_unref(m);
  dbus_message_unref(r);
  CHECK(ble.isConnected());
  for (auto* s : ble.takeSignals()) dbus_message_unref(s);  // release-all after subscribe

  CHECK(ble.write(HIDEvent::makeKeyboard(ModLeftShift, keys)));
  auto sig = ble.takeSignals();
  CHECK_EQ(sig.size(), 1);
  if (sig.size() == 1) {
    CHECK(!strcmp(dbus_message_get_path(sig[0]), kb->path.c_str()));
    CHECK(!strcmp(dbus_message_get_member(sig[0]), "PropertiesChanged"));
    DBusMessageIter it, dict, e, v;
    dbus_message_iter_init(sig[0], &it);
    dbus_message_iter_next(&it);
    dbus_message_iter_recurse(&it, &dict);
    dbus_message_iter_recurse(&dict, &e);
    dbus_message_iter_next(&e);
    dbus_message_iter_recurse(&e, &v);
    auto value = bytesOf(&v);
    CHECK_EQ(value.size(), 8);
    CHECK_EQ(value[0], ModLeftShift);
    CHECK_EQ(value[2], 0x04);
  }
  for (auto* s : sig) dbus_message_unref(s);

  // host writes the LED output report
  m = call(led->path.c_str(), "org.bluez.GattCharacteristic1", "WriteValue");
  DBusMessageIter it, a, d;
  dbus_message_iter_init_append(m, &it);
  dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "y", &a);
  uint8_t caps = 0x02;
  dbus_message_iter_append_basic(&a, DBUS_TYPE_BYTE, &caps);
  dbus_message_iter_close_container(&it, &a);
  dbus_message_iter_open_container(&it, DBUS_TYPE_ARRAY, "{sv}", &d);
  dbus_message_iter_close_container(&it, &d);
  r = ble.handle(m);
  CHECK_EQ(dbus_message_get_type(r), DBUS_MESSAGE_TYPE_METHOD_RETURN);
  CHECK_EQ(ble.keyboardLeds(), 0x02);
  dbus_message_unref(m);
  dbus_message_unref(r);

  m = call(kb->path.c_str(), "org.bluez.GattCharacteristic1", "StopNotify");
  r = ble.handle(m);
  dbus_message_unref(m);
  dbus_message_unref(r);
  CHECK(!ble.isConnected());
}

int main() {
  RUN(gatt_objects);
  RUN(report_map_long_read);
  RUN(notifications_and_leds);
  return testResult();
}
