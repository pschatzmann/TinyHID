#pragma once
/**
 * @file IdfBluedroid.h
 * @brief Starts the Bluetooth controller (BTDM) and Bluedroid once; shared by the ESP-IDF Bluetooth ports.
 */
#include "esp_bt.h"
#include "esp_bt_main.h"

namespace thid {

/// Starts the controller and Bluedroid if not yet running; returns true when Bluedroid is enabled.
inline bool idfBluedroidStart() {
  if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_ENABLED) return true;
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_IDLE) {
    esp_bt_controller_config_t cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    if (esp_bt_controller_init(&cfg) != ESP_OK) return false;
  }
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED &&
      esp_bt_controller_enable(ESP_BT_MODE_BTDM) != ESP_OK)
    return false;
  if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_UNINITIALIZED && esp_bluedroid_init() != ESP_OK) return false;
  return esp_bluedroid_enable() == ESP_OK;
}

}  // namespace thid
