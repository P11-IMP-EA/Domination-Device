#include <Arduino.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#include "../common/network_config.h"
#include "../common/protocol.h"

using namespace domination;

namespace {

constexpr uint32_t kTimeSyncIntervalMs = 2000;

class GatewayRadio {
 public:
  bool begin() {
    preferences_.begin("radio", false);
    loadPeers();
    WiFi.mode(WIFI_STA);
    esp_wifi_set_channel(kRadioChannel, WIFI_SECOND_CHAN_NONE);
    if (esp_now_init() != ESP_OK) return false;
    esp_now_set_pmk(kPrimaryMasterKey);
    instance_ = this;
    esp_now_register_recv_cb(onReceiveStatic);
    for (const auto &peer : peers_) if (peer.configured) registerPeer(peer);
    return true;
  }

  void poll() {
    if (Serial.available()) {
      String line = Serial.readStringUntil('\n');
      line.trim();
      if (line.length()) processJson(line);
    }
    const uint32_t now = millis();
    if (now - lastTimeSyncMs_ >= kTimeSyncIntervalMs) {
      lastTimeSyncMs_ = now;
      sendTimeSync(now);
    }
  }

 private:
  static GatewayRadio *instance_;
  static void onReceiveStatic(const uint8_t *mac, const uint8_t *data, int length) {
    if (instance_) instance_->onReceive(mac, data, length);
  }

  void onReceive(const uint8_t *, const uint8_t *data, int length) {
    if (length != sizeof(RadioPacket)) return;
    RadioPacket packet;
    memcpy(&packet, data, sizeof(packet));
    if (!validatePacket(packet) || (packet.targetId != kGatewayId && packet.targetId != kBroadcastId)) return;
    JsonDocument output;
    output["protocol_version"] = kProtocolVersion;
    output["session_id"] = packet.sessionId;
    output["seq"] = packet.sequence;
    output["tower_id"] = packet.sourceId;
    output["timestamp"] = packet.timestampMs;
    if (packet.type == static_cast<uint8_t>(PacketType::State)) {
      output["type"] = "state";
      JsonObject payload = output["payload"].to<JsonObject>();
      const auto &state = packet.payload.state;
      payload["match_state"] = state.matchState;
      payload["owner"] = state.owner;
      payload["point_winner"] = state.pointWinner;
      payload["capturing_team"] = state.capturingTeam;
      payload["secured"] = static_cast<bool>(state.secured);
      payload["active_tower_mask"] = state.activeTowerMask;
      payload["capture_permille"] = state.capturePermille;
      payload["yellow_ms"] = state.yellowMs;
      payload["pink_ms"] = state.pinkMs;
      payload["match_elapsed_ms"] = state.matchElapsedMs;
      payload["rssi"] = state.rssi;
    } else if (packet.type == static_cast<uint8_t>(PacketType::Ack)) {
      output["type"] = "ack";
      JsonObject payload = output["payload"].to<JsonObject>();
      payload["acknowledged_seq"] = packet.payload.ack.acknowledgedSeq;
      payload["command"] = packet.payload.ack.command;
      payload["accepted"] = static_cast<bool>(packet.payload.ack.accepted);
      payload["phase"] = packet.payload.ack.phase;
    } else return;
    serializeJson(output, Serial);
    Serial.println();
  }

  void processJson(const String &line) {
    JsonDocument input;
    if (deserializeJson(input, line)) {
      error("invalid_json");
      return;
    }
    const String type = input["type"] | "";
    if (type == "pair") {
      const int id = input["tower_id"] | -1;
      const String mac = input["mac"] | "";
      pair(id, mac);
    } else if (type == "info") {
      info();
    } else if (type == "command") {
      sendCommand(input);
    } else {
      error("unknown_type");
    }
  }

  void sendCommand(JsonDocument &input) {
    const uint32_t sessionId = input["session_id"] | 0;
    const uint32_t sequence = input["seq"] | ++sequence_;
    JsonObject payload = input["payload"];
    for (JsonVariant targetValue : input["targets"].as<JsonArray>()) {
      const uint8_t target = targetValue.as<uint8_t>();
      if (target >= kMaxTowers || !peers_[target].configured) continue;
      RadioPacket packet{};
      packet.type = static_cast<uint8_t>(PacketType::Command);
      packet.sourceId = kGatewayId;
      packet.targetId = target;
      packet.ttl = 1;
      packet.sessionId = sessionId;
      packet.sequence = sequence;
      packet.timestampMs = millis();
      auto &command = packet.payload.command;
      command.command = payload["command"] | 0;
      command.team = payload["team"] | 0;
      command.activeTowerMask = payload["active_tower_mask"] | 0x03;
      command.phase = payload["phase"] | 0;
      command.executeAtMs = payload["execute_at_ms"] | (millis() + 1500);
      command.captureMs = payload["capture_ms"] | 5000;
      command.pointWinMs = payload["point_win_ms"] | 600000;
      command.matchDurationMs = payload["match_duration_ms"] | 1200000;
      command.yellowMs = payload["yellow_ms"] | 0;
      command.pinkMs = payload["pink_ms"] | 0;
      sealPacket(packet);
      esp_now_send(peers_[target].mac, reinterpret_cast<const uint8_t *>(&packet), sizeof(packet));
    }
    JsonDocument output;
    output["type"] = "dispatched";
    output["seq"] = sequence;
    serializeJson(output, Serial); Serial.println();
  }

  void sendTimeSync(uint32_t now) {
    for (uint8_t id = 0; id < kMaxTowers; ++id) {
      if (!peers_[id].configured) continue;
      RadioPacket packet{};
      packet.type = static_cast<uint8_t>(PacketType::TimeSync);
      packet.sourceId = kGatewayId;
      packet.targetId = id;
      packet.sequence = ++sequence_;
      packet.timestampMs = now;
      packet.payload.timeSync.requestSeq = packet.sequence;
      packet.payload.timeSync.gatewayTimeMs = now;
      sealPacket(packet);
      esp_now_send(peers_[id].mac, reinterpret_cast<const uint8_t *>(&packet), sizeof(packet));
    }
  }

  void pair(int id, const String &macText) {
    if (id < 0 || id >= static_cast<int>(kMaxTowers)) { error("invalid_tower_id"); return; }
    uint8_t mac[6];
    if (!parseMac(macText, mac)) { error("invalid_mac"); return; }
    if (peers_[id].configured && esp_now_is_peer_exist(peers_[id].mac)) esp_now_del_peer(peers_[id].mac);
    peers_[id].id = id;
    memcpy(peers_[id].mac, mac, 6);
    peers_[id].configured = true;
    savePeers();
    registerPeer(peers_[id]);
    JsonDocument output;
    output["type"] = "paired"; output["tower_id"] = id; output["mac"] = formatMac(mac);
    serializeJson(output, Serial); Serial.println();
  }

  void registerPeer(const PeerRecord &record) {
    esp_now_peer_info_t peer{};
    memcpy(peer.peer_addr, record.mac, 6);
    peer.channel = kRadioChannel;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = true;
    memcpy(peer.lmk, kLocalMasterKey, 16);
    if (!esp_now_is_peer_exist(record.mac)) esp_now_add_peer(&peer);
  }

  void info() {
    JsonDocument output;
    output["type"] = "gateway_info";
    output["mac"] = WiFi.macAddress();
    output["channel"] = kRadioChannel;
    JsonArray peers = output["peers"].to<JsonArray>();
    for (const auto &peer : peers_) if (peer.configured) {
      JsonObject item = peers.add<JsonObject>(); item["tower_id"] = peer.id; item["mac"] = formatMac(peer.mac);
    }
    serializeJson(output, Serial); Serial.println();
  }

  void error(const char *message) {
    JsonDocument output; output["type"] = "error"; output["message"] = message;
    serializeJson(output, Serial); Serial.println();
  }
  void loadPeers() {
    if (preferences_.getBytesLength("peers") == sizeof(peers_)) preferences_.getBytes("peers", peers_, sizeof(peers_));
  }
  void savePeers() { preferences_.putBytes("peers", peers_, sizeof(peers_)); }

  Preferences preferences_;
  PeerRecord peers_[kMaxTowers]{};
  uint32_t sequence_ = 0;
  uint32_t lastTimeSyncMs_ = 0;
};

GatewayRadio *GatewayRadio::instance_ = nullptr;
GatewayRadio gateway;

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  if (!gateway.begin()) {
    Serial.println("{\"type\":\"error\",\"message\":\"esp_now_init_failed\"}");
    return;
  }
  Serial.printf("{\"type\":\"gateway_ready\",\"mac\":\"%s\",\"channel\":%u}\n",
                WiFi.macAddress().c_str(), kRadioChannel);
}

void loop() {
  gateway.poll();
  delay(2);
}
