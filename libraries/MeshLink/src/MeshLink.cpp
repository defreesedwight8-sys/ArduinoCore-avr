/*
  MeshLink.cpp - see MeshLink.h for the protocol description.
  Released to the public domain.
*/

#include "MeshLink.h"

#define MESHLINK_SOF1 0xAA
#define MESHLINK_SOF2 0x55

MeshLink::MeshLink(Stream &stream, uint8_t nodeId)
    : _stream(stream), _nodeId(nodeId) {
  resetParser();
}

void MeshLink::begin() {
  resetParser();
}

void MeshLink::resetParser() {
  _state = WAIT_SOF1;
  _rxIndex = 0;
}

uint8_t MeshLink::crc8(const uint8_t *data, uint8_t len) {
  uint8_t crc = 0x00;
  for (uint8_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; bit++) {
      if (crc & 0x80)
        crc = (uint8_t)((crc << 1) ^ 0x07);
      else
        crc <<= 1;
    }
  }
  return crc;
}

bool MeshLink::send(uint8_t dst, uint8_t type, const uint8_t *data, uint8_t len) {
  if (len > MESHLINK_MAX_PAYLOAD)
    return false;

  // CRC covers dst,src,type,len then the payload. We checksum the 4-byte header
  // first, then continue the same running CRC over the payload -- no need to
  // copy the whole frame into a temporary buffer.
  uint8_t header[4] = { dst, _nodeId, type, len };
  uint8_t crc = crc8(header, 4);
  for (uint8_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; bit++)
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
  }

  _stream.write(MESHLINK_SOF1);
  _stream.write(MESHLINK_SOF2);
  _stream.write(dst);
  _stream.write(_nodeId);
  _stream.write(type);
  _stream.write(len);
  if (len && data)
    _stream.write(data, len);
  _stream.write(crc);
  return true;
}

bool MeshLink::sendText(uint8_t dst, const char *str) {
  uint8_t len = 0;
  while (str[len] && len < MESHLINK_MAX_PAYLOAD)
    len++;
  return send(dst, MESH_MSG_TEXT, (const uint8_t *)str, len);
}

bool MeshLink::sendByte(uint8_t dst, uint8_t type, uint8_t value) {
  return send(dst, type, &value, 1);
}

bool MeshLink::receive() {
  while (_stream.available() > 0) {
    uint8_t b = (uint8_t)_stream.read();

    switch (_state) {
      case WAIT_SOF1:
        if (b == MESHLINK_SOF1)
          _state = WAIT_SOF2;
        break;

      case WAIT_SOF2:
        // Allow a run of SOF1 bytes before SOF2 (resync friendly).
        if (b == MESHLINK_SOF2)
          _state = READ_DST;
        else if (b != MESHLINK_SOF1)
          _state = WAIT_SOF1;
        break;

      case READ_DST:
        _rxDst = b;
        _state = READ_SRC;
        break;

      case READ_SRC:
        _rxSrc = b;
        _state = READ_TYPE;
        break;

      case READ_TYPE:
        _rxType = b;
        _state = READ_LEN;
        break;

      case READ_LEN:
        _rxLen = b;
        if (_rxLen > MESHLINK_MAX_PAYLOAD) {
          // Bad length -- drop and resync.
          resetParser();
        } else {
          _rxIndex = 0;
          _state = (_rxLen == 0) ? READ_CRC : READ_PAYLOAD;
        }
        break;

      case READ_PAYLOAD:
        _rxPayload[_rxIndex++] = b;
        if (_rxIndex >= _rxLen)
          _state = READ_CRC;
        break;

      case READ_CRC: {
        uint8_t header[4] = { _rxDst, _rxSrc, _rxType, _rxLen };
        uint8_t crc = crc8(header, 4);
        // Continue CRC over the payload.
        for (uint8_t i = 0; i < _rxLen; i++) {
          crc ^= _rxPayload[i];
          for (uint8_t bit = 0; bit < 8; bit++)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07)
                               : (uint8_t)(crc << 1);
        }
        bool ok = (crc == b);
        resetParser();
        if (ok && (_rxDst == _nodeId || _rxDst == MESHLINK_BROADCAST))
          return true; // a valid frame for us
        // Otherwise keep draining the buffer for the next frame.
        break;
      }

      default:
        resetParser();
        break;
    }
  }
  return false;
}
