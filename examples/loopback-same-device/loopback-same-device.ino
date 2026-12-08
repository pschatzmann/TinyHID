// The stream path on one board: input -> StreamOutput -> LoopbackStream -> StreamInput -> output.
// Shows the routing; replace the generated input by a real one (BLE, USB, CH9350 ...).
// Runs on any board (ESP32, RP2040).

#include "TinyHID.h"

/// Types "hello" every 5 seconds.
class DemoInput : public HIDInput {
 public:
  bool begin() override { return true; }
  const char* name() const override { return "demo"; }
  void loop() override {
    static const uint8_t keys[] = {0x0B, 0x08, 0x0F, 0x0F, 0x12, 0x28};  // h e l l o Enter
    if (millis() - last_ < (idx_ == 0 ? 5000u : 50u)) return;
    last_ = millis();
    uint8_t k[6] = {0};
    if (!released_) {
      k[0] = keys[idx_];
      released_ = true;
    } else {
      released_ = false;
      idx_ = (idx_ + 1) % sizeof(keys);
    }
    emit(HIDEvent::makeKeyboard(0, k));
  }

 private:
  uint32_t last_ = 0;
  size_t idx_ = 0;
  bool released_ = false;
};

LoopbackStream<1024> loopback;
DemoInput demo;
StreamOutput streamOut(loopback);
StreamInput streamIn(loopback);
PrintOutput printer(Serial);
KeyboardTextSink text;
HIDBridge bridge;

void onLine(const char* line, uint16_t, void*) {
  Serial.print("text: ");
  Serial.println(line);
}

void setup() {
  Serial.begin(115200);
  text.setCallback(onLine);
  int iDemo = bridge.addInput(demo);
  int iStream = bridge.addInput(streamIn);
  int oStream = bridge.addOutput(streamOut);
  int oPrint = bridge.addOutput(printer);
  int oText = bridge.addOutput(text);
  bridge.route(iDemo, oStream);   // demo -> stream
  bridge.route(iStream, oPrint);  // stream -> serial monitor
  bridge.route(iStream, oText);
  bridge.begin();
}

void loop() { bridge.loop(); }
