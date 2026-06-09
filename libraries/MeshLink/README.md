# MeshLink

Make several Arduinos talk to each other wirelessly, using ESP32 modules as the
radio. Each Arduino exchanges small, addressed, CRC-checked messages — sensor
readings in one direction, commands in the other — over a tiny shared protocol.

```
 [Arduino 1]            [Arduino 2]            [Arduino 3]
     |  UART                 |  UART                 |  UART
 [ESP32 1] ))) ESP-NOW ((( [ESP32 2] ))) ESP-NOW ((( [ESP32 3]
     \__________________________ wireless _________________________/
```

Arduino Unos / Nanos / Megas have no radio of their own, so each one is wired to
an ESP32 over a short serial link. The ESP32s talk to each other with **ESP-NOW**
— a connectionless, low-latency, broadcast radio protocol that needs no WiFi
router and no pairing. A frame sent by any Arduino reaches every other node.

## What's in the box

| File | Runs on | Role |
|------|---------|------|
| `src/MeshLink.{h,cpp}` | Arduino (AVR) | The node library: framing, addressing, CRC. |
| `examples/SensorNode` | Arduino | Two-way demo: broadcasts A0 readings, drives the LED on command. |
| `examples/Commander`  | Arduino | Sends LED on/off commands to a target node, prints acks. |
| `examples/Esp32Bridge`| ESP32   | Transparent UART ⇄ ESP-NOW bridge. Identical on every ESP32. |

## The protocol

Every message is one frame, identical on the Arduino UART and across ESP-NOW:

```
0xAA 0x55 | dst | src | type | len | payload[len] | crc8
```

* `dst` / `src` — 1-byte node ids. `dst = 0xFF` (`MESHLINK_BROADCAST`) reaches all nodes.
* `type` — application message type: `MESH_MSG_SENSOR`, `MESH_MSG_COMMAND`, `MESH_MSG_ACK`, `MESH_MSG_TEXT`, or your own.
* `crc8` — CRC-8 (poly 0x07) over `dst…payload`; corrupt frames are dropped.

The ESP32 bridge only reads the `len` byte to find frame boundaries — it never
inspects the contents. All addressing and integrity checks happen on the Arduino
endpoints, so you can extend the message types without touching the ESP32.

## Wiring (per board)

```
   Arduino D11 (TX) --[1k]--+--[2k]-- GND        (5V->3.3V divider)
                            +------------------- ESP32 GPIO16 (RX2)
   Arduino D10 (RX) ----------------------------- ESP32 GPIO17 (TX2)
   Arduino GND      ----------------------------- ESP32 GND   (must be common)
```

The divider protects the ESP32's 3.3V input from the Uno's 5V TX line. The
ESP32→Arduino direction needs no divider. On a 3.3V Arduino you can wire both
lines directly. `D10`/`D11` are `SoftwareSerial`, leaving the USB serial port
free for the Serial Monitor.

## Quick start

1. **Install:** copy this `MeshLink` folder into your Arduino `libraries`
   directory (or it ships with this core). Install the **esp32** boards package
   for the bridge.
2. **Flash the ESP32s:** open `examples/Esp32Bridge`, select your ESP32 board,
   and upload the *same* sketch to every ESP32.
3. **Flash the Arduinos:** open `examples/SensorNode`, set a unique `NODE_ID`
   on each board (1, 2, 3, …), and upload.
4. **Watch:** open the Serial Monitor (115200 baud) on each Arduino. Each board
   prints the sensor values broadcast by the others.
5. **Send a command:** flash `examples/Commander` onto one board (set
   `TARGET_ID` to the node you want to control). Press the button — the target
   node's LED toggles and an ack comes back.

## Using the library in your own sketch

```cpp
#include <MeshLink.h>
#include <SoftwareSerial.h>

SoftwareSerial link(10, 11);     // RX, TX to the ESP32
MeshLink mesh(link, /*nodeId=*/1);

void setup() {
  link.begin(9600);
  mesh.begin();
}

void loop() {
  // send a reading to everyone
  mesh.sendByte(MESHLINK_BROADCAST, MESH_MSG_SENSOR, analogRead(A0) >> 2);

  // receive anything addressed to us (or broadcast)
  if (mesh.receive()) {
    uint8_t from = mesh.from();
    uint8_t t    = mesh.type();
    const uint8_t *data = mesh.payload();
    uint8_t n    = mesh.length();
    // ... act on it ...
  }
}
```

### Tips

* **Baud rate:** `SoftwareSerial` is reliable up to ~38400. For higher
  throughput, wire the Arduino's *hardware* UART to the ESP32 and pass `Serial`
  (or `Serial1` on a Mega) to `MeshLink` instead — but then you lose the USB
  monitor on that port.
* **Payload size:** up to `MESHLINK_MAX_PAYLOAD` (32) bytes per frame, which
  fits comfortably in one ESP-NOW packet.
* **Range / channel:** all ESP32s must be on the same WiFi channel. The bridge
  uses the current channel (0); if your boards don't hear each other, pin them
  to an explicit channel in both `WiFi` and the peer config.
