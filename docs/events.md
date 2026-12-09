# Routing and Processing Events

## Routing

By default every input goes to every output (each output only takes the event types it supports). `route()` sets explicit routes:

```cpp
int ble = bridge.addInput(bleIn);
int net = bridge.addInput(streamIn);
int usb = bridge.addOutput(usbOut);
int log = bridge.addOutput(printer);
bridge.route(ble, usb);                                  // all events
bridge.route(net, log, eventMask(EventType::Keyboard));  // only keyboard events
```

Inputs may call `emit()` from any task, core or interrupt: the bridge queues the events and passes them to the outputs in `loop()`.

## Processing events in your own code

The simplest way is a `CallbackOutput`: add it to the bridge like any other output and it calls your function for every event routed to it:

```cpp
void onEvent(const HIDEvent& e, void* ctx) {
  switch (e.type) {
    case EventType::Keyboard:  // e.keyboard.modifiers, e.keyboard.keys[6]: the current state, not deltas
      break;
    case EventType::Mouse:     // e.mouse.buttons, x, y, wheel, pan; e.mouse.absolute: x/y in 0..32767
      break;
    case EventType::Consumer:  // e.consumer.usage (0 = released)
      break;
    case EventType::Gamepad:   // e.gamepad.axes[6], hat, buttons
      break;
    case EventType::DeviceAdded:  // e.info: transport, kinds, vid, pid, name
    case EventType::DeviceRemoved:
    case EventType::ReleaseAll:
    default:
      break;
  }
}

CallbackOutput handler(onEvent);
...
bridge.addOutput(handler);  // before bridge.begin()
```

- The constructor is `CallbackOutput(callback, ctx = nullptr, mask = kAllEvents)`. `ctx` is passed to the callback unchanged (e.g. a pointer to your own object); a lambda without captures works as callback too.
- `mask` selects the event types, e.g. `eventMask(EventType::Keyboard) | eventMask(EventType::Mouse)`; `bridge.route()` selects which inputs reach the handler.
- The callback runs in `bridge.loop()`, on the task that calls it, never in a BLE/USB callback.
- `e.source` is the index of the input (the return value of `addInput()`), `e.device` the device slot within that input; `e.deviceKey()` combines both.
- `Raw` and `Descriptor` events (original reports and report descriptors) only arrive when the mask includes them and the input produces them.

For more control (own `begin()`, `loop()`, `isConnected()`), derive a class from `HIDOutput` and implement `write(const HIDEvent&)`, `name()` and optionally `supportedMask()`.

Other ready-made outputs: `PrintOutput` prints the events to any `Print`, and `KeyboardTextSink` turns keystrokes into text lines with a callback `void(const char* line, uint16_t device, void* ctx)` (see the [ch9350-scanner](../examples/ch9350-scanner) example).

To feed your own events into the bridge, derive a class from `HIDInput` and call `emit()`, e.g. `emit(HIDEvent::makeKeyboard(modifiers, keys))`. `emit()` can be called from any task or interrupt.

### Example: keyboard and mouse at the same time

On the ESP32, one `BLEHIDInput` connects to up to 3 BLE devices, e.g. a keyboard and a mouse (on the Pico W to one). A single `CallbackOutput` receives the events of both; `e.type` tells them apart and `e.device` says which device sent them:

```cpp
#include "TinyHID.h"
#include "TinyHID/BLEHIDInput.h"

BLEHIDInput bleIn;             // BLE keyboard + mouse
HIDBridge bridge;

void onEvent(const HIDEvent& e, void*) {
  switch (e.type) {
    case EventType::Keyboard:   // current state: modifiers + up to 6 pressed keys
      Serial.printf("dev %u keys mod=%02x %02x\n", e.device, e.keyboard.modifiers, e.keyboard.keys[0]);
      break;
    case EventType::Mouse:      // relative move, buttons, wheel
      Serial.printf("dev %u mouse x=%d y=%d btn=%u\n", e.device, e.mouse.x, e.mouse.y, e.mouse.buttons);
      break;
    case EventType::DeviceAdded:
      Serial.printf("dev %u connected: %s\n", e.device, e.info.name);
      break;
    default:
      break;
  }
}

CallbackOutput handler(onEvent);

void setup() {
  Serial.begin(115200);
  bridge.addInput(bleIn);
  bridge.addOutput(handler);
  bridge.begin();
}

void loop() { bridge.loop(); }
```

- Put the keyboard into pairing mode until it is connected, then the mouse. Bonded devices reconnect by themselves after a restart.
- Keyboard events carry the full state (all keys held now), not single key presses: compare `keys[]` with the previous event to detect presses and releases.
- If keyboard and mouse use different connections, add one input per connection; `e.source` is the value returned by `addInput()`:

  ```cpp
  BLEHIDInput bleIn;                  // e.g. BLE keyboard
  CH9350Input usbIn(Serial1);         // e.g. USB mouse via a CH9350 module
  int ble = bridge.addInput(bleIn);   // e.source == ble for its events
  int usb = bridge.addInput(usbIn);   // e.source == usb
  ```

- To forward both instead of handling them, add an output such as `USBHIDOutput` or `BLEHIDOutput` in place of the callback: keyboard and mouse then appear there as one combined device.
