/*
  MeshLink.h - Lightweight framed messaging for Arduino <-> ESP32 mesh links.

  MeshLink lets several Arduino boards exchange small messages with each other
  through ESP32 modules acting as a wireless (ESP-NOW) bridge:

      [Arduino]--UART--[ESP32] ))) ESP-NOW ((( [ESP32]--UART--[Arduino]

  Each board is given a 1-byte node id. Messages can be addressed to a single
  node or broadcast to every node (MESHLINK_BROADCAST). Every frame carries a
  message type so the same link can carry both sensor reports and commands.

  Wire format (identical on the Arduino UART and across ESP-NOW):

      0xAA 0x55 | dst | src | type | len | payload[len] | crc8

  - 0xAA 0x55 : start-of-frame sync bytes
  - dst       : destination node id (0xFF = broadcast)
  - src       : source node id
  - type      : application message type (see MESH_MSG_* below)
  - len       : payload length, 0..MESHLINK_MAX_PAYLOAD
  - payload   : len bytes of application data
  - crc8      : CRC-8 (poly 0x07) over dst,src,type,len,payload

  This file is released to the public domain.
*/

#ifndef MESHLINK_H
#define MESHLINK_H

#include <Arduino.h>

// Reserved node id: a frame sent to this id is delivered to every node.
#define MESHLINK_BROADCAST 0xFF

// Maximum application payload per frame. Kept small so a frame always fits in
// a single ESP-NOW packet (max 250 bytes) with room to spare.
#define MESHLINK_MAX_PAYLOAD 32

// Suggested message types. These are conventions, not enforced -- you are free
// to define your own type values in your sketch.
#define MESH_MSG_SENSOR  0x01  // a sensor reading / telemetry
#define MESH_MSG_COMMAND 0x02  // a command for an actuator
#define MESH_MSG_ACK     0x03  // acknowledgement
#define MESH_MSG_TEXT    0x04  // a human-readable string

class MeshLink {
public:
  // stream : the serial port wired to this board's ESP32 (e.g. Serial, or a
  //          SoftwareSerial instance). nodeId : this board's address.
  MeshLink(Stream &stream, uint8_t nodeId);

  // Reset the receive state machine. Call once in setup() after the underlying
  // serial port has been begin()'d.
  void begin();

  // Send a raw payload to dst. Returns false if len is too large.
  bool send(uint8_t dst, uint8_t type, const uint8_t *data, uint8_t len);

  // Convenience helpers.
  bool sendText(uint8_t dst, const char *str);
  bool sendByte(uint8_t dst, uint8_t type, uint8_t value);

  // Non-blocking. Drains whatever bytes are available on the stream and feeds
  // them through the frame parser. Returns true exactly once for each complete,
  // CRC-valid frame whose destination is this node id or the broadcast id.
  // When it returns true, the accessors below describe that frame.
  bool receive();

  // Details of the most recently received frame (valid after receive()==true).
  uint8_t from() const { return _rxSrc; }
  uint8_t to() const { return _rxDst; }
  uint8_t type() const { return _rxType; }
  uint8_t length() const { return _rxLen; }
  const uint8_t *payload() const { return _rxPayload; }

  uint8_t id() const { return _nodeId; }

  // CRC-8 (poly 0x07, init 0x00). Exposed so the ESP32 bridge can share it.
  static uint8_t crc8(const uint8_t *data, uint8_t len);

private:
  void resetParser();

  Stream &_stream;
  uint8_t _nodeId;

  // Receive state machine.
  enum RxState { WAIT_SOF1, WAIT_SOF2, READ_DST, READ_SRC,
                 READ_TYPE, READ_LEN, READ_PAYLOAD, READ_CRC };
  uint8_t _state;
  uint8_t _rxDst, _rxSrc, _rxType, _rxLen, _rxIndex;
  uint8_t _rxPayload[MESHLINK_MAX_PAYLOAD];
};

#endif // MESHLINK_H
