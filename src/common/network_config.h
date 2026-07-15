#pragma once

#include <Arduino.h>

namespace domination {

constexpr uint8_t kRadioChannel = 6;

// Claves de desarrollo. Antes de usar el equipo en una partida, reemplazarlas en
// ambos firmwares y volver a flashear todos los nodos.
constexpr uint8_t kPrimaryMasterKey[16] = {
    0x44, 0x4f, 0x4d, 0x49, 0x4e, 0x41, 0x54, 0x49,
    0x4f, 0x4e, 0x2d, 0x50, 0x4d, 0x4b, 0x31, 0x21};
constexpr uint8_t kLocalMasterKey[16] = {
    0x41, 0x49, 0x52, 0x53, 0x4f, 0x46, 0x54, 0x2d,
    0x4c, 0x4d, 0x4b, 0x2d, 0x30, 0x30, 0x31, 0x21};

struct PeerRecord {
  uint8_t id = 0xFF;
  uint8_t mac[6]{};
  bool configured = false;
};

inline bool parseMac(const String &text, uint8_t out[6]) {
  unsigned int values[6];
  if (sscanf(text.c_str(), "%x:%x:%x:%x:%x:%x", &values[0], &values[1],
             &values[2], &values[3], &values[4], &values[5]) != 6) return false;
  for (uint8_t i = 0; i < 6; ++i) out[i] = static_cast<uint8_t>(values[i]);
  return true;
}

inline String formatMac(const uint8_t mac[6]) {
  char value[18];
  snprintf(value, sizeof(value), "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(value);
}

}  // namespace domination
