// Bluetooth Classic HID on the original ESP32 with ESP-IDF (no Arduino core needed: the
// library uses its small Print/Stream replacement, Serial is the IDF console).
//
// HOST (default): a Bluetooth Classic keyboard/mouse is found by discovery (put it into pairing
//                 mode); the events are printed and typed text lines are shown.
// DEVICE:         the ESP32 is a Bluetooth keyboard that types "hello" every 5 seconds.
//
//   . $IDF_PATH/export.sh && idf.py set-target esp32 && idf.py build flash monitor
#include "nvs_flash.h"

#include "TinyHID.h"
#include "TinyHID/ports/esp32/IdfBTHIDInput.h"
#include "TinyHID/ports/esp32/IdfBTHIDOutput.h"

#ifndef MODE_DEVICE
#define MODE_DEVICE 0
#endif

/// Types "hello" + Enter every 5 seconds.
class DemoInput : public HIDInput {
 public:
  bool begin() override { return true; }
  const char* name() const override { return "demo"; }
  void loop() override {
    static const uint8_t keys[] = {0x0B, 0x08, 0x0F, 0x0F, 0x12, 0x28};
    if (millis() - last_ < (idx_ == 0 && !pressed_ ? 5000u : 30u)) return;
    last_ = millis();
    uint8_t k[6] = {0};
    if (!pressed_) k[0] = keys[idx_];
    else idx_ = (idx_ + 1) % sizeof(keys);
    pressed_ = !pressed_;
    emit(HIDEvent::makeKeyboard(0, k));
  }

 private:
  uint32_t last_ = 0;
  size_t idx_ = 0;
  bool pressed_ = false;
};

#if !MODE_DEVICE
static void onLine(const char* line, uint16_t, void*) { printf("text: %s\n", line); }
#endif

extern "C" void app_main() {
  nvs_flash_init();  // bonding keys
  THID_LOGGER.begin(Serial, Logger::LogLevel::Info);
  static HIDBridge bridge;
#if MODE_DEVICE
  static DemoInput demo;
  static IdfBTHIDOutput btOut("TinyHID");
  bridge.addInput(demo);
  bridge.addOutput(btOut);
#else
  static IdfBTHIDInput btIn;
  static PrintOutput printer(Serial);
  static KeyboardTextSink text(onLine);
  bridge.addInput(btIn);
  bridge.addOutput(printer);
  bridge.addOutput(text);
#endif
  bridge.begin();
  while (true) {
    bridge.loop();
    delay(2);
  }
}
