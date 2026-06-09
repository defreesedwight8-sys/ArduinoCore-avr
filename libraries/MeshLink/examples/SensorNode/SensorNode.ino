/*
  MeshLink example: SensorNode
  -----------------------------------------------------------------------------
  A two-way node for an Arduino (Uno / Nano / Pro Mini / Mega ...).

  It does BOTH directions over the wireless mesh:
    * OUT: every second it reads a sensor on A0 and broadcasts the value.
    * IN : it listens for COMMAND messages and drives the on-board LED (pin 13).

  Flash this onto two (or more) Arduinos. Give each one a different NODE_ID
  below. Each Arduino is wired to its own ESP32 running the Esp32Bridge sketch;
  the ESP32s carry the messages between boards over ESP-NOW.

  ---- Wiring (Arduino  <->  ESP32) -------------------------------------------
        Arduino D11 (TX) ----[1k]---+----[2k]---- GND      ESP32 GPIO16 (RX2)
                                    |
                                    +------------------------ to ESP32 RX
        Arduino D10 (RX) ------------------------------------ ESP32 GPIO17 (TX2)
        Arduino GND      ------------------------------------ ESP32 GND

  The resistor divider on the Arduino->ESP32 line drops the Uno's 5V TX down to
  ~3.3V so it is safe for the ESP32 input. The ESP32->Arduino direction needs no
  divider (3.3V is a valid HIGH for the AVR). If you use a 3.3V Arduino, you can
  connect the lines directly.

  This example is in the public domain.
*/

#include <MeshLink.h>
#include <SoftwareSerial.h>

// --- Per-board configuration: change this for each Arduino! -----------------
#define NODE_ID 1          // give every board a unique id (1, 2, 3, ...)

// Software serial to the ESP32. Keep the speed modest for SoftwareSerial.
#define LINK_RX_PIN 10     // Arduino RX  <- ESP32 TX (GPIO17)
#define LINK_TX_PIN 11     // Arduino TX  -> ESP32 RX (GPIO16, via divider)
#define LINK_BAUD   9600

#define SENSOR_PIN  A0
#define LED_PIN     13
#define SEND_INTERVAL_MS 1000UL

SoftwareSerial link(LINK_RX_PIN, LINK_TX_PIN);
MeshLink mesh(link, NODE_ID);

unsigned long lastSend = 0;

void setup() {
  pinMode(LED_PIN, OUTPUT);
  Serial.begin(115200);     // USB serial monitor for debugging
  link.begin(LINK_BAUD);    // serial link to the ESP32
  mesh.begin();
  Serial.print(F("MeshLink SensorNode ready, id="));
  Serial.println(NODE_ID);
}

void loop() {
  // ---- OUTGOING: broadcast a sensor reading once per interval --------------
  unsigned long now = millis();
  if (now - lastSend >= SEND_INTERVAL_MS) {
    lastSend = now;
    uint16_t value = analogRead(SENSOR_PIN);
    uint8_t payload[2] = { (uint8_t)(value >> 8), (uint8_t)(value & 0xFF) };
    mesh.send(MESHLINK_BROADCAST, MESH_MSG_SENSOR, payload, 2);
    Serial.print(F("TX sensor=")); Serial.println(value);
  }

  // ---- INCOMING: handle any messages addressed to us (or broadcast) --------
  if (mesh.receive()) {
    switch (mesh.type()) {
      case MESH_MSG_SENSOR: {
        uint16_t v = 0;
        if (mesh.length() == 2)
          v = ((uint16_t)mesh.payload()[0] << 8) | mesh.payload()[1];
        Serial.print(F("RX sensor from node "));
        Serial.print(mesh.from());
        Serial.print(F(" = "));
        Serial.println(v);
        break;
      }
      case MESH_MSG_COMMAND: {
        // Convention: 1 byte, non-zero = LED on, zero = LED off.
        uint8_t on = (mesh.length() >= 1) ? mesh.payload()[0] : 0;
        digitalWrite(LED_PIN, on ? HIGH : LOW);
        Serial.print(F("RX command from node "));
        Serial.print(mesh.from());
        Serial.print(F(": LED "));
        Serial.println(on ? F("ON") : F("OFF"));
        // Acknowledge back to the sender.
        mesh.sendByte(mesh.from(), MESH_MSG_ACK, on);
        break;
      }
      case MESH_MSG_TEXT:
        Serial.print(F("RX text from node "));
        Serial.print(mesh.from());
        Serial.print(F(": "));
        for (uint8_t i = 0; i < mesh.length(); i++)
          Serial.write(mesh.payload()[i]);
        Serial.println();
        break;
      case MESH_MSG_ACK:
        Serial.print(F("RX ack from node "));
        Serial.println(mesh.from());
        break;
      default:
        break;
    }
  }
}
