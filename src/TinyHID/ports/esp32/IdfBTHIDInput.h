#pragma once
/**
 * @file IdfBTHIDInput.h
 * @brief Bluetooth Classic HID host on the original ESP32 with ESP-IDF's esp_hidh (Bluedroid).
 *
 * Only for builds with your own sdkconfig (ESP-IDF with Arduino as component), with
 * CONFIG_BT_ENABLED, CONFIG_BT_BLUEDROID_ENABLED, CONFIG_BT_CLASSIC_ENABLED, CONFIG_BT_HID_ENABLED
 * and CONFIG_BT_HID_HOST_ENABLED. The precompiled arduino-esp32 libraries do not enable HID host.
 * Do not combine with NimBLE-Arduino (Bluedroid and NimBLE cannot run together).
 */
#include "sdkconfig.h"

#if !defined(CONFIG_BT_HID_HOST_ENABLED) && !defined(THID_IGNORE_SDKCONFIG)
#error "IdfBTHIDInput needs an ESP-IDF build with CONFIG_BT_HID_HOST_ENABLED (see examples/idf-classic-bt)"
#endif

#include "esp_bt.h"
#include "esp_bt_device.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_hidh.h"
#include "esp_hidh_bluedroid.h"

#include "IdfBluedroid.h"

#include "../../core/HIDInput.h"
#include "../../core/HIDReportParser.h"
#include "../../core/Logger.h"

namespace thid {

/**
 * @brief Discovers Bluetooth Classic peripherals (keyboards, mice, gamepads), connects and
 * converts their reports with HIDReportParser. One device at a time (device number 0).
 * Pairing: Secure Simple Pairing "Just Works"; legacy PIN devices get setPin() (default "0000");
 * a passkey to type on the keyboard is logged.
 */
class IdfBTHIDInput : public HIDInput {
 public:
  /// Bluetooth Classic host that appears as `deviceName`.
  explicit IdfBTHIDInput(const char* deviceName = "TinyHID") : deviceName_(deviceName) { instance() = this; }

  /// Connect to this address instead of discovering (e.g. a known keyboard).
  void setPeerAddress(const uint8_t bda[6]) {
    memcpy(peer_, bda, 6);
    havePeer_ = true;
  }
  /// PIN for devices that need legacy pairing (default "0000").
  void setPin(const char* pin) { pin_ = pin; }
  /// Also emit the report descriptor and original reports.
  void setRawEvents(bool on) { raw_ = on; }

  /// Starts Bluedroid and the HID host.
  bool begin() override {
    if (!idfBluedroidStart()) {
      THID_LOGGER.error("bt-in: bluedroid start failed");
      return false;
    }
    esp_bt_gap_set_device_name(deviceName_);
    esp_bt_gap_register_callback(gapCallback);
    esp_bt_sp_param_t param = ESP_BT_SP_IOCAP_MODE;
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    esp_bt_gap_set_security_param(param, &iocap, sizeof(iocap));
    esp_hidh_config_t cfg = {};
    cfg.callback = hidhCallback;
    cfg.event_stack_size = 4096;
    cfg.callback_arg = this;
    if (esp_hidh_init(&cfg) != ESP_OK) {
      THID_LOGGER.error("bt-in: esp_hidh_init failed");
      return false;
    }
    return true;
  }

  /// Emits connect and disconnect events reported by the callbacks.
  void loop() override {
    if (passkey_ >= 0) {
      THID_LOGGER.info("bt-in: type %06ld and Enter on the keyboard", (long)passkey_);
      passkey_ = -1;
    }
    if (opened_) {
      opened_ = false;
      emit(HIDEvent::makeDeviceAdded(Transport::BTClassic, parser_.kinds(), vid_, pid_, name_, 0));
      if (raw_) emitDescriptor(map_, mapLen_, 0);
      THID_LOGGER.info("bt-in: connected '%s'", name_);
    }
    if (closed_) {
      closed_ = false;
      emit(HIDEvent::makeDeviceRemoved(0));
      THID_LOGGER.info("bt-in: disconnected");
    }
    if (dev_ || connecting_) return;
    if (found_ || havePeer_) {
      found_ = false;
      connecting_ = true;
      esp_hidh_dev_open(peer_, ESP_HID_TRANSPORT_BT, 0);
      return;
    }
    if (!discovering_ && millis() - lastScan_ > 1000) {
      discovering_ = true;
      lastScan_ = millis();
      esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 8, 0);
    }
  }

  /// True while a device is connected.
  bool isConnected() const override { return dev_ != nullptr; }
  /// Returns "bt-in".
  const char* name() const override { return "bt-in"; }

  /// The single instance (used by the ESP-IDF callbacks).
  static IdfBTHIDInput*& instance() {
    static IdfBTHIDInput* self = nullptr;
    return self;
  }

 private:
  const char* deviceName_;
  const char* pin_ = "0000";
  bool raw_ = false;
  esp_bd_addr_t peer_ = {0};
  bool havePeer_ = false;
  volatile bool found_ = false, discovering_ = false, connecting_ = false, opened_ = false, closed_ = false;
  volatile long passkey_ = -1;
  esp_hidh_dev_t* volatile dev_ = nullptr;
  uint32_t lastScan_ = 0;
  HIDReportParser parser_;
  uint8_t map_[THID_MAX_DESCRIPTOR];
  size_t mapLen_ = 0;
  char name_[24] = {0};
  uint16_t vid_ = 0, pid_ = 0;

  // Bluedroid task
  static void gapCallback(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* p) {
    IdfBTHIDInput* self = instance();
    if (!self) return;
    switch (event) {
      case ESP_BT_GAP_DISC_RES_EVT:
        for (int i = 0; i < p->disc_res.num_prop; i++) {
          esp_bt_gap_dev_prop_t& prop = p->disc_res.prop[i];
          if (prop.type != ESP_BT_GAP_DEV_PROP_COD) continue;
          uint32_t cod = *(uint32_t*)prop.val;
          if (esp_bt_gap_get_cod_major_dev(cod) == ESP_BT_COD_MAJOR_DEV_PERIPHERAL && !self->found_) {
            memcpy(self->peer_, p->disc_res.bda, 6);
            self->found_ = true;
            esp_bt_gap_cancel_discovery();
          }
        }
        break;
      case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
        if (p->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) self->discovering_ = false;
        break;
      case ESP_BT_GAP_PIN_REQ_EVT: {
        esp_bt_pin_code_t code = {0};
        size_t n = strlen(self->pin_);
        if (n > ESP_BT_PIN_CODE_LEN) n = ESP_BT_PIN_CODE_LEN;
        memcpy(code, self->pin_, n);
        esp_bt_gap_pin_reply(p->pin_req.bda, true, (uint8_t)n, code);
        break;
      }
      case ESP_BT_GAP_CFM_REQ_EVT:
        esp_bt_gap_ssp_confirm_reply(p->cfm_req.bda, true);
        break;
      case ESP_BT_GAP_KEY_NOTIF_EVT:
        self->passkey_ = (long)p->key_notif.passkey;
        break;
      default:
        break;
    }
  }

  // esp_hidh event task
  static void hidhCallback(void* arg, esp_event_base_t, int32_t id, void* data) {
    IdfBTHIDInput* self = (IdfBTHIDInput*)arg;
    esp_hidh_event_data_t* p = (esp_hidh_event_data_t*)data;
    switch ((esp_hidh_event_t)id) {
      case ESP_HIDH_OPEN_EVENT:
        self->connecting_ = false;
        if (p->open.status != ESP_OK) break;
        self->dev_ = p->open.dev;
        self->onOpen(p->open.dev);
        break;
      case ESP_HIDH_INPUT_EVENT:
        self->onInput(p->input.report_id, p->input.data, p->input.length);
        break;
      case ESP_HIDH_CLOSE_EVENT:
        self->connecting_ = false;
        if (self->dev_) {
          esp_hidh_dev_free(p->close.dev);
          self->dev_ = nullptr;
          self->closed_ = true;
        }
        break;
      default:
        break;
    }
  }

  void onOpen(esp_hidh_dev_t* dev) {
    size_t n = 0;
    esp_hid_raw_report_map_t* maps = nullptr;
    mapLen_ = 0;
    if (esp_hidh_dev_report_maps_get(dev, &n, &maps) == ESP_OK && n > 0) {
      mapLen_ = maps[0].len > sizeof(map_) ? sizeof(map_) : maps[0].len;
      memcpy(map_, maps[0].data, mapLen_);
    }
    if (!parser_.parse(map_, mapLen_)) parser_.setBootKeyboard();
    const char* nm = esp_hidh_dev_name_get(dev);
    strncpy(name_, nm ? nm : "BT HID", sizeof(name_) - 1);
    vid_ = esp_hidh_dev_vendor_id_get(dev);
    pid_ = esp_hidh_dev_product_id_get(dev);
    opened_ = true;
  }

  /// esp_hidh delivers the report without the id byte; the parser expects it when the map uses ids.
  void onInput(uint16_t reportId, const uint8_t* data, uint16_t len) {
    if (raw_) emit(HIDEvent::makeRaw((uint8_t)reportId, data, len, 0));
    uint8_t buf[THID_RAW_MAX + 1];
    size_t n = 0;
    if (parser_.usesReportIds()) buf[n++] = (uint8_t)reportId;
    if (len > THID_RAW_MAX) len = THID_RAW_MAX;
    memcpy(buf + n, data, len);
    HIDEvent ev[4];
    int c = parser_.decode(buf, n + len, ev, 4, 0);
    for (int i = 0; i < c; i++) emit(ev[i]);
  }
};

}  // namespace thid
