/*
  MeshLink example: Esp32Bridge
  -----------------------------------------------------------------------------
  Turns an ESP32 into a transparent wireless bridge between an Arduino's serial
  link and the ESP-NOW radio mesh:

        [Arduino]==UART==>[ESP32]  ))) ESP-NOW ((( wireless to every other ESP32

  Flash this onto every ESP32 in the project (the sketch is identical on all of
  them -- ESP-NOW broadcast means no pairing or addresses to configure). Each
  ESP32 is wired to one Arduino running the SensorNode sketch.

  How it works:
    * UART  -> radio : it reassembles complete MeshLink frames arriving from the
                       Arduino and re-broadcasts each one as a single ESP-NOW
                       packet. Sending whole frames keeps frame boundaries intact
                       across the radio.
    * radio -> UART  : every ESP-NOW packet received is written straight back out
                       to the Arduino, byte for byte.

  The ESP32 never needs to understand the message contents -- the addressing,
  typing and CRC checking all happen on the Arduino endpoints. It only needs to
  know where one frame ends and the next begins, which it learns from the frame's
  length byte.

  ---- Wiring -- see the SensorNode sketch for the matching Arduino side. -------
        ESP32 GPIO16 (RX2) <- Arduino TX (through a 5V->3.3V divider on a 5V Uno)
        ESP32 GPIO17 (TX2) -> Arduino RX
        ESP32 GND          -- Arduino GND   (common ground is required)

  Requires the ESP32 Arduino core (Boards Manager: "esp32 by Espressif Systems").
  Public domain.
*/

#include <esp_now.h>
#include <WiFi.h>

// --- Serial link to the Arduino ---------------------------------------------
#define LINK_BAUD    9600        // must match the Arduino's link speed
#define LINK_RX_PIN  16          // ESP32 RX2  <- Arduino TX
#define LINK_TX_PIN  17          // ESP32 TX2  -> Arduino RX
HardwareSerial &Link = Serial2;

// --- MeshLink frame constants (must match MeshLink.h) -----------------------
#define MESHLINK_SOF1        0xAA
#define MESHLINK_SOF2        0x55
#define MESHLINK_MAX_PAYLOAD 32
// Largest possible frame: 2 sync + dst + src + type + len + payload + crc.
#define MESHLINK_MAX_FRAME   (2 + 4 + MESHLINK_MAX_PAYLOAD + 1)

static const uint8_t BROADCAST_MAC[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

// --- UART frame reassembly state --------------------------------------------
static uint8_t  frameBuf[MESHLINK_MAX_FRAME];
static uint8_t  frameLen   = 0;   // bytes collected so far
static uint8_t  payloadLen = 0;   // value of the frame's len byte
enum RxState { WAIT_SOF1, WAIT_SOF2, READ_HEADER, READ_PAYLOAD, READ_CRC };
static RxState  state = WAIT_SOF1;
static uint8_t  headerCount = 0;  // dst,src,type,len = 4 header bytes
static uint8_t  payloadCount = 0;

// ESP-NOW receive callback signatures differ across core versions.
#if defined(ESP_ARDUINO_VERSION) && \
    (ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0))
void onEspNowRecv(const esp_now_recv_info_t *, const uint8_t *data, int len) {
#else
void onEspNowRecv(const uint8_t *, const uint8_t *data, int len) {
#endif
  // A received radio packet is already a complete frame -- hand it to the
  // Arduino verbatim.
  if (len > 0)
    Link.write(data, len);
}

void resetFrame() {
  state = WAIT_SOF1;
  frameLen = 0;
  headerCount = 0;
  payloadCount = 0;
  payloadLen = 0;
}

void setup() {
  Serial.begin(115200);                       // USB debug console
  Link.begin(LINK_BAUD, SERIAL_8N1, LINK_RX_PIN, LINK_TX_PIN);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();                          // ESP-NOW only, no AP association
  Serial.print("ESP32 bridge MAC: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed -- halting.");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onEspNowRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BROADCAST_MAC, 6);
  peer.channel = 0;                           // use the current WiFi channel
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK)
    Serial.println("Failed to add broadcast peer.");

  Serial.println("Bridge ready.");
}

// Feed one byte through the frame reassembler. When a full frame is collected,
// broadcast it over ESP-NOW.
void feedByte(uint8_t b) {
  switch (state) {
    case WAIT_SOF1:
      if (b == MESHLINK_SOF1) {
        frameBuf[0] = b;
        frameLen = 1;
        state = WAIT_SOF2;
      }
      break;

    case WAIT_SOF2:
      if (b == MESHLINK_SOF2) {
        frameBuf[frameLen++] = b;
        headerCount = 0;
        state = READ_HEADER;
      } else if (b != MESHLINK_SOF1) {
        resetFrame();
      }
      break;

    case READ_HEADER:
      frameBuf[frameLen++] = b;
      headerCount++;
      if (headerCount == 4) {            // dst,src,type,len collected
        payloadLen = b;                  // the 4th header byte is len
        if (payloadLen > MESHLINK_MAX_PAYLOAD) {
          resetFrame();                  // invalid -- resync
        } else {
          payloadCount = 0;
          state = (payloadLen == 0) ? READ_CRC : READ_PAYLOAD;
        }
      }
      break;

    case READ_PAYLOAD:
      frameBuf[frameLen++] = b;
      if (++payloadCount >= payloadLen)
        state = READ_CRC;
      break;

    case READ_CRC:
      frameBuf[frameLen++] = b;          // CRC byte completes the frame
      esp_now_send(BROADCAST_MAC, frameBuf, frameLen);
      resetFrame();
      break;
  }
}

void loop() {
  while (Link.available() > 0)
    feedByte((uint8_t)Link.read());
}
