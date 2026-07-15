#pragma once

#include <Arduino.h>
#include <cstring>

namespace domination {

constexpr uint16_t kProtocolMagic = 0xD04D;
constexpr uint8_t kProtocolVersion = 1;
constexpr uint8_t kGatewayId = 0xFE;
constexpr uint8_t kBroadcastId = 0xFF;
constexpr size_t kMaxTowers = 6;

enum class PacketType : uint8_t {
  State = 1,
  Command = 2,
  Ack = 3,
  TimeSync = 4,
};

enum class CommandType : uint8_t {
  Configure = 1,
  Start = 2,
  Pause = 3,
  Resume = 4,
  Finish = 5,
  Reset = 6,
  SetOwner = 7,
  SetTimes = 8,
};

enum class MatchState : uint8_t { Waiting = 0, Active = 1, Paused = 2, Finished = 3 };
enum class Team : uint8_t { Neutral = 0, Yellow = 1, Pink = 2 };

struct __attribute__((packed)) StatePayload {
  uint8_t matchState;
  uint8_t owner;
  uint8_t pointWinner;
  uint8_t capturingTeam;
  uint8_t secured;
  uint8_t activeTowerMask;
  uint16_t capturePermille;
  uint32_t yellowMs;
  uint32_t pinkMs;
  uint32_t matchElapsedMs;
  int8_t rssi;
  uint8_t reserved[3];
};

struct __attribute__((packed)) CommandPayload {
  uint8_t command;
  uint8_t team;
  uint8_t activeTowerMask;
  uint8_t phase;  // 0 prepare, 1 commit, 2 abort
  uint32_t executeAtMs;
  uint32_t captureMs;
  uint32_t pointWinMs;
  uint32_t matchDurationMs;
  uint32_t yellowMs;
  uint32_t pinkMs;
};

struct __attribute__((packed)) AckPayload {
  uint32_t acknowledgedSeq;
  uint8_t command;
  uint8_t accepted;
  uint8_t phase;
  uint8_t reserved;
};

struct __attribute__((packed)) TimeSyncPayload {
  uint32_t requestSeq;
  uint32_t gatewayTimeMs;
  uint32_t towerReceiveMs;
};

union __attribute__((packed)) PacketPayload {
  StatePayload state;
  CommandPayload command;
  AckPayload ack;
  TimeSyncPayload timeSync;
};

struct __attribute__((packed)) RadioPacket {
  uint16_t magic;
  uint8_t version;
  uint8_t type;
  uint8_t sourceId;
  uint8_t targetId;
  uint8_t ttl;
  uint8_t flags;
  uint32_t sessionId;
  uint32_t sequence;
  uint32_t timestampMs;
  PacketPayload payload;
  uint32_t crc;
};

inline uint32_t crc32(const uint8_t *data, size_t length) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & static_cast<uint32_t>(-(crc & 1u)));
    }
  }
  return ~crc;
}

inline void sealPacket(RadioPacket &packet) {
  packet.magic = kProtocolMagic;
  packet.version = kProtocolVersion;
  packet.crc = 0;
  packet.crc = crc32(reinterpret_cast<const uint8_t *>(&packet), sizeof(packet));
}

inline bool validatePacket(const RadioPacket &packet) {
  if (packet.magic != kProtocolMagic || packet.version != kProtocolVersion) return false;
  RadioPacket copy = packet;
  const uint32_t expected = copy.crc;
  copy.crc = 0;
  return expected == crc32(reinterpret_cast<const uint8_t *>(&copy), sizeof(copy));
}

inline const char *teamName(Team team) {
  switch (team) {
    case Team::Yellow: return "AMARILLO";
    case Team::Pink: return "ROSA";
    default: return "NEUTRAL";
  }
}

}  // namespace domination
