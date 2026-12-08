#pragma once
/**
 * @file IdfBTHIDOutput.h
 * @brief Bluetooth Classic HID device on the original ESP32 with ESP-IDF's esp_bt_hid_device API.
 *
 * Only for builds with your own sdkconfig (ESP-IDF with Arduino as component), with
 * CONFIG_BT_ENABLED, CONFIG_BT_BLUEDROID_ENABLED, CONFIG_BT_CLASSIC_ENABLED, CONFIG_BT_HID_ENABLED
 * and CONFIG_BT_HID_DEVICE_ENABLED.
 */
#include "sdkconfig.h"

#if !defined(CONFIG_BT_HID_DEVICE_ENABLED) && !defined(THID_IGNORE_SDKCONFIG)
#error "IdfBTHIDOutput needs an ESP-IDF build with CONFIG_BT_HID_DEVICE_ENABLED (see examples/idf-classic-bt)"
#endif

#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_hidd_api.h"

#include "IdfBluedroid.h"

#include "../../core/Logger.h"
#include "../../core/ReportOutput.h"

namespace thid {


/**
 * @brief The ESP32 appears as a Bluetooth Classic keyboard/mouse/consumer/gamepad device.
 * Discoverable while no host is connected; pairing with Secure Simple Pairing "Just Works".
 */
class IdfBTHIDOutput : public ReportOutput {
 public:
  /// Bluetooth Classic HID device `name` with the selected descriptor parts.
  explicit IdfBTHIDOutput(const char* name = "TinyHID", uint8_t parts = PartKeyboardMouse) : name_(name) {
    setParts(parts);
    instance() = this;
  }

  /// Starts Bluedroid and registers the HID device.
  bool begin() override {
    if (!idfBluedroidStart()) {
      THID_LOGGER.error("bt-hid: bluedroid start failed");
      return false;
    }
    descLen_ = descriptor(desc_, sizeof(desc_));
    esp_bt_gap_set_device_name(name_);
    esp_bt_cod_t cod = {};
    cod.major = ESP_BT_COD_MAJOR_DEV_PERIPHERAL;
    cod.minor = 0x30;  // keyboard + pointing device (combo)
    cod.service = ESP_BT_COD_SRVC_LMTD_DISCOVER;
    esp_bt_gap_set_cod(cod, ESP_BT_INIT_COD);
    esp_bt_sp_param_t param = ESP_BT_SP_IOCAP_MODE;
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    esp_bt_gap_set_security_param(param, &iocap, sizeof(iocap));
    esp_bt_hid_device_register_callback(callback);
    return esp_bt_hid_device_init() == ESP_OK;
  }

  /// True while a host is connected.
  bool isConnected() const override { return connected_; }
  /// Returns "bt-hid".
  const char* name() const override { return "bt-hid"; }

  /// The single instance (used by the ESP-IDF callbacks).
  static IdfBTHIDOutput*& instance() {
    static IdfBTHIDOutput* self = nullptr;
    return self;
  }

 protected:
  bool sendReport(uint8_t id, const uint8_t* data, size_t len) override {
    if (!connected_ || len > sizeof(buf_)) return false;
    memcpy(buf_, data, len);
    return esp_bt_hid_device_send_report(ESP_HIDD_REPORT_TYPE_INTRDATA, id, (uint16_t)len, buf_) == ESP_OK;
  }

 private:
  const char* name_;
  uint8_t desc_[kMaxReportDescriptorSize];
  size_t descLen_ = 0;
  uint8_t buf_[THID_RAW_MAX];
  volatile bool connected_ = false;
  esp_hidd_app_param_t app_ = {};
  esp_hidd_qos_param_t qos_ = {};

  // Bluedroid task
  static void callback(esp_hidd_cb_event_t event, esp_hidd_cb_param_t* p) {
    IdfBTHIDOutput* self = instance();
    if (!self) return;
    switch (event) {
      case ESP_HIDD_INIT_EVT:
        if (p->init.status == ESP_HIDD_SUCCESS) {
          self->app_.name = self->name_;
          self->app_.description = "TinyHID";
          self->app_.provider = "TinyHID";
          self->app_.subclass = 0xC0;  // keyboard + pointing device
          self->app_.desc_list = self->desc_;
          self->app_.desc_list_len = (int)self->descLen_;
          esp_bt_hid_device_register_app(&self->app_, &self->qos_, &self->qos_);
        }
        break;
      case ESP_HIDD_REGISTER_APP_EVT:
        esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
        break;
      case ESP_HIDD_OPEN_EVT:
        if (p->open.conn_status == ESP_HIDD_CONN_STATE_CONNECTED) {
          self->connected_ = true;
          esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_NON_DISCOVERABLE);
        }
        break;
      case ESP_HIDD_CLOSE_EVT:
        self->connected_ = false;
        esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
        break;
      default:
        break;
    }
  }
};

}  // namespace thid
