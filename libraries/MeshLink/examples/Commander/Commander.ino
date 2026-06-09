/*
  MeshLink example: Commander
  -----------------------------------------------------------------------------
  Sends COMMAND messages to another node to turn its LED on and off, and prints
  the acknowledgements it gets back. Use it together with the SensorNode sketch
  to see the "command" direction of the mesh in action.

  A push-button between pin 2 and GND toggles the target node's LED on each
  press. If you don't have a button wired, it falls back to auto-toggling once
  every two seconds (see USE_BUTTON below).

  Flash this onto an Arduino that is wired to its own ESP32 (Esp32Bridge sketch),
  exactly like the SensorNode wiring. Set TARGET_ID to the node you want to
  command.

  Public domain.
*/

#include <MeshLink.h>
#include <SoftwareSerial.h>

#define NODE_ID    9         // this commander's own id (keep it unique)
#define TARGET_ID  1         // the node whose LED we control

#define LINK_RX_PIN 10
#define LINK_TX_PIN 11
#define LINK_BAUD   9600

#define BUTTON_PIN  2
#define USE_BUTTON  1        // set to 0 to auto-toggle without a button

SoftwareSerial link(LINK_RX_PIN, LINK_TX_PIN);
MeshLink mesh(link, NODE_ID);

bool ledState = false;
unsigned long lastToggle = 0;
int lastButton = HIGH;

void sendToggle() {
  ledState = !ledState;
  mesh.sendByte(TARGET_ID, MESH_MSG_COMMAND, ledState ? 1 : 0);
  Serial.print(F("TX command to node "));
  Serial.print(TARGET_ID);
  Serial.print(F(": LED "));
  Serial.println(ledState ? F("ON") : F("OFF"));
}

void setup() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Serial.begin(115200);
  link.begin(LINK_BAUD);
  mesh.begin();
  Serial.print(F("MeshLink Commander ready, id="));
  Serial.println(NODE_ID);
}

void loop() {
#if USE_BUTTON
  int button = digitalRead(BUTTON_PIN);
  if (lastButton == HIGH && button == LOW) {   // falling edge = press
    sendToggle();
    delay(30);                                  // simple debounce
  }
  lastButton = button;
#else
  if (millis() - lastToggle >= 2000) {
    lastToggle = millis();
    sendToggle();
  }
#endif

  // Print acknowledgements coming back from the target.
  if (mesh.receive() && mesh.type() == MESH_MSG_ACK) {
    Serial.print(F("RX ack from node "));
    Serial.print(mesh.from());
    Serial.print(F(": LED is "));
    Serial.println(mesh.payload()[0] ? F("ON") : F("OFF"));
  }
}
