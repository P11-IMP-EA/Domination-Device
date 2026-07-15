#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <TFT_eSPI.h>
#include <Adafruit_FRAM_I2C.h>

#include "../common/game_engine.h"
#include "../common/network_config.h"
#include "../common/protocol.h"

#ifndef TOWER_ID
#define TOWER_ID 0
#endif

using namespace domination;

namespace {

constexpr uint8_t PIN_BUTTON_YELLOW = 4;
constexpr uint8_t PIN_BUTTON_PINK = 5;
constexpr uint8_t PIN_LED_R = 6;
constexpr uint8_t PIN_LED_G = 7;
constexpr uint8_t PIN_LED_B = 15;
constexpr uint8_t PIN_LED_W = 16;
constexpr uint8_t PIN_SOUNDER = 17;
constexpr uint32_t kDebounceMs = 35;
constexpr uint32_t kStateBroadcastMs = 500;
constexpr uint32_t kStalePeerMs = 3000;
constexpr uint32_t kFlashCheckpointMs = 15000;
constexpr uint32_t kFramCheckpointMs = 1000;

class DebouncedButton {
 public:
  explicit DebouncedButton(uint8_t pin) : pin_(pin) {}
  void begin() { pinMode(pin_, INPUT_PULLUP); raw_ = stable_ = digitalRead(pin_) == LOW; }
  void update(uint32_t now) {
    const bool next = digitalRead(pin_) == LOW;
    if (next != raw_) { raw_ = next; changedAt_ = now; }
    if (next != stable_ && GameEngine::elapsed(now, changedAt_) >= kDebounceMs) stable_ = next;
  }
  bool pressed() const { return stable_; }
 private:
  uint8_t pin_;
  bool raw_ = false;
  bool stable_ = false;
  uint32_t changedAt_ = 0;
};

class StateStore {
 public:
  bool begin() {
    preferences_.begin("domination", false);
    framAvailable_ = fram_.begin(0x50, &Wire);
    return framAvailable_;
  }

  bool load(GameSnapshot &snapshot) {
    if (framAvailable_) {
      auto *bytes = reinterpret_cast<uint8_t *>(&snapshot);
      if (!fram_.read(0, bytes, sizeof(snapshot))) return false;
      GameSnapshot copy = snapshot;
      const uint32_t expected = copy.crc;
      copy.crc = 0;
      if (copy.marker == 0x47414D45 && expected == crc32(reinterpret_cast<uint8_t *>(&copy), sizeof(copy))) return true;
    }
    return preferences_.getBytesLength("snapshot") == sizeof(snapshot) &&
           preferences_.getBytes("snapshot", &snapshot, sizeof(snapshot)) == sizeof(snapshot);
  }

  void save(const GameSnapshot &snapshot, bool forceFlash) {
    if (framAvailable_) {
      auto *bytes = const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(&snapshot));
      fram_.write(0, bytes, sizeof(snapshot));
    }
    if (!framAvailable_ || forceFlash) preferences_.putBytes("snapshot", &snapshot, sizeof(snapshot));
  }

  bool framAvailable() const { return framAvailable_; }

 private:
  Preferences preferences_;
  Adafruit_FRAM_I2C fram_;
  bool framAvailable_ = false;
};

struct RemoteTower {
  bool seen = false;
  uint32_t receivedAtMs = 0;
  StatePayload state{};
};

class RadioNetwork {
 public:
  using CommandHandler = void (*)(const CommandPayload &, uint32_t, uint32_t);

  bool begin(CommandHandler handler) {
    handler_ = handler;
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

  void pollSerial() {
    if (!Serial.available()) return;
    String line = Serial.readStringUntil('\n');
    line.trim();
    if (line == "INFO") {
      Serial.printf("TOWER %c MAC %s CHANNEL %u\n", 'A' + TOWER_ID,
                    WiFi.macAddress().c_str(), kRadioChannel);
      listPeers();
      return;
    }
    if (!line.startsWith("PAIR ")) return;
    const int separator = line.indexOf(' ', 5);
    if (separator < 0) return;
    const uint8_t id = static_cast<uint8_t>(line.substring(5, separator).toInt());
    uint8_t mac[6];
    if (!parseMac(line.substring(separator + 1), mac)) {
      Serial.println("ERR MAC");
      return;
    }
    setPeer(id, mac);
  }

  void sendState(const GameEngine &game, uint32_t nowMs, uint16_t capturePermille) {
    RadioPacket packet{};
    packet.type = static_cast<uint8_t>(PacketType::State);
    packet.sourceId = TOWER_ID;
    packet.targetId = kBroadcastId;
    packet.ttl = 1;
    packet.sessionId = game.sessionId();
    packet.sequence = ++sequence_;
    packet.timestampMs = synchronizedTime(nowMs);
    auto &state = packet.payload.state;
    state.matchState = static_cast<uint8_t>(game.matchState());
    state.owner = static_cast<uint8_t>(game.owner());
    state.pointWinner = static_cast<uint8_t>(game.pointWinner());
    state.capturingTeam = static_cast<uint8_t>(game.capturingTeam());
    state.secured = game.secured();
    state.activeTowerMask = game.config().activeTowerMask;
    state.capturePermille = capturePermille;
    state.yellowMs = game.yellowMs();
    state.pinkMs = game.pinkMs();
    state.matchElapsedMs = game.matchElapsedMs();
    state.rssi = lastRssi_;
    sealPacket(packet);
    sendToAll(packet);
  }

  const RemoteTower &remote(uint8_t id) const { return remotes_[id]; }
  bool isStale(uint8_t id, uint32_t nowMs) const {
    return !remotes_[id].seen || GameEngine::elapsed(nowMs, remotes_[id].receivedAtMs) > kStalePeerMs;
  }
  int32_t clockOffsetMs() const { return clockOffsetMs_; }
  uint32_t synchronizedTime(uint32_t localMs) const { return localMs + clockOffsetMs_; }

 private:
  static RadioNetwork *instance_;
  static void onReceiveStatic(const uint8_t *mac, const uint8_t *data, int length) {
    if (instance_) instance_->onReceive(mac, data, length);
  }

  void onReceive(const uint8_t *, const uint8_t *data, int length) {
    if (length != sizeof(RadioPacket)) return;
    RadioPacket packet;
    memcpy(&packet, data, sizeof(packet));
    if (!validatePacket(packet) || (packet.targetId != TOWER_ID && packet.targetId != kBroadcastId)) return;
    if (packet.sourceId < kMaxTowers) {
      if (packet.sequence <= lastSequence_[packet.sourceId] &&
          lastSequence_[packet.sourceId] - packet.sequence < 0x7FFFFFFFu) return;
      lastSequence_[packet.sourceId] = packet.sequence;
    }
    if (packet.type == static_cast<uint8_t>(PacketType::State) && packet.sourceId < kMaxTowers) {
      remotes_[packet.sourceId].seen = true;
      remotes_[packet.sourceId].receivedAtMs = millis();
      remotes_[packet.sourceId].state = packet.payload.state;
    } else if (packet.type == static_cast<uint8_t>(PacketType::Command)) {
      clockOffsetMs_ = static_cast<int32_t>(packet.timestampMs - millis());
      if (handler_) handler_(packet.payload.command, packet.sessionId, packet.sequence);
      sendAck(packet);
    } else if (packet.type == static_cast<uint8_t>(PacketType::TimeSync)) {
      const int32_t sample = static_cast<int32_t>(packet.payload.timeSync.gatewayTimeMs - millis());
      clockOffsetMs_ = clockOffsetMs_ == 0 ? sample : (clockOffsetMs_ * 3 + sample) / 4;
    }
  }

  void sendAck(const RadioPacket &received) {
    RadioPacket ack{};
    ack.type = static_cast<uint8_t>(PacketType::Ack);
    ack.sourceId = TOWER_ID;
    ack.targetId = received.sourceId;
    ack.sessionId = received.sessionId;
    ack.sequence = ++sequence_;
    ack.timestampMs = synchronizedTime(millis());
    ack.payload.ack.acknowledgedSeq = received.sequence;
    ack.payload.ack.command = received.payload.command.command;
    ack.payload.ack.accepted = 1;
    ack.payload.ack.phase = received.payload.command.phase;
    sealPacket(ack);
    sendToId(received.sourceId, ack);
  }

  void sendToAll(const RadioPacket &packet) {
    for (const auto &peer : peers_) if (peer.configured) esp_now_send(peer.mac, reinterpret_cast<const uint8_t *>(&packet), sizeof(packet));
  }

  void sendToId(uint8_t id, const RadioPacket &packet) {
    for (const auto &peer : peers_) if (peer.configured && peer.id == id) {
      esp_now_send(peer.mac, reinterpret_cast<const uint8_t *>(&packet), sizeof(packet));
      return;
    }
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

  void setPeer(uint8_t id, const uint8_t mac[6]) {
    if (id >= 7 || id == TOWER_ID) { Serial.println("ERR ID"); return; }
    PeerRecord &record = peers_[id < kMaxTowers ? id : kMaxTowers];
    if (record.configured && esp_now_is_peer_exist(record.mac)) esp_now_del_peer(record.mac);
    record.id = id == 6 ? kGatewayId : id;
    memcpy(record.mac, mac, 6);
    record.configured = true;
    savePeers();
    registerPeer(record);
    Serial.printf("OK PAIR %u %s\n", id, formatMac(mac).c_str());
  }

  void loadPeers() {
    if (preferences_.getBytesLength("peers") == sizeof(peers_)) preferences_.getBytes("peers", peers_, sizeof(peers_));
  }
  void savePeers() { preferences_.putBytes("peers", peers_, sizeof(peers_)); }
  void listPeers() {
    for (const auto &peer : peers_) if (peer.configured) Serial.printf("PEER %u %s\n", peer.id, formatMac(peer.mac).c_str());
  }

  Preferences preferences_;
  PeerRecord peers_[kMaxTowers + 1]{};
  RemoteTower remotes_[kMaxTowers]{};
  uint32_t lastSequence_[kMaxTowers]{};
  uint32_t sequence_ = 0;
  int32_t clockOffsetMs_ = 0;
  int8_t lastRssi_ = 0;
  CommandHandler handler_ = nullptr;
};

RadioNetwork *RadioNetwork::instance_ = nullptr;

struct ScheduledCommand {
  bool pending = false;
  bool armed = false;
  CommandPayload payload{};
  uint32_t sessionId = 0;
  uint32_t sequence = 0;
};

GameEngine game;
StateStore store;
RadioNetwork network;
DebouncedButton yellowButton(PIN_BUTTON_YELLOW);
DebouncedButton pinkButton(PIN_BUTTON_PINK);
TFT_eSPI display;
ScheduledCommand scheduled;
uint32_t lastExecutedCommandSeq = 0;
uint32_t lastBroadcastMs = 0;
uint32_t lastSaveMs = 0;
uint32_t lastDisplayMs = 0;
Team previousOwner = Team::Neutral;
bool previousSecured = false;
uint32_t soundSignalUntilMs = 0;

void queueCommand(const CommandPayload &payload, uint32_t sessionId, uint32_t sequence) {
  if (sequence <= lastExecutedCommandSeq) return;
  if (payload.phase == 0) {
    if (sequence < scheduled.sequence || (sequence == scheduled.sequence && scheduled.armed)) return;
    scheduled.pending = true;
    scheduled.armed = false;
    scheduled.payload = payload;
    scheduled.sessionId = sessionId;
    scheduled.sequence = sequence;
  } else if (payload.phase == 1 && scheduled.pending && sequence == scheduled.sequence) {
    scheduled.armed = true;
  } else if (payload.phase == 2 && scheduled.pending && sequence == scheduled.sequence) {
    scheduled.pending = false;
    scheduled.armed = false;
  }
}

void executeScheduled(uint32_t nowMs) {
  if (!scheduled.pending || !scheduled.armed) return;
  const uint32_t networkNow = network.synchronizedTime(nowMs);
  if (static_cast<int32_t>(networkNow - scheduled.payload.executeAtMs) < 0) return;
  const auto &command = scheduled.payload;
  const auto type = static_cast<CommandType>(command.command);
  if (type == CommandType::Configure) {
    GameConfig config{command.captureMs, command.pointWinMs, command.matchDurationMs, command.activeTowerMask};
    game.configure(config);
  } else if (type == CommandType::Start) {
    GameConfig config{command.captureMs, command.pointWinMs, command.matchDurationMs, command.activeTowerMask};
    game.configure(config);
    game.start(nowMs, scheduled.sessionId);
  } else if (type == CommandType::Pause) game.pause(nowMs);
  else if (type == CommandType::Resume) game.resume(nowMs);
  else if (type == CommandType::Finish) game.finish(nowMs);
  else if (type == CommandType::Reset) game.reset(nowMs, scheduled.sessionId);
  else if (type == CommandType::SetOwner) game.setOwner(static_cast<Team>(command.team));
  else if (type == CommandType::SetTimes) game.setTimes(command.yellowMs, command.pinkMs);
  lastExecutedCommandSeq = scheduled.sequence;
  scheduled.pending = false;
  scheduled.armed = false;
}

uint16_t teamColor(Team team) {
  if (team == Team::Yellow) return TFT_YELLOW;
  if (team == Team::Pink) return display.color565(255, 45, 140);
  return TFT_LIGHTGREY;
}

String formatTime(uint32_t ms) {
  char output[12];
  const uint32_t seconds = ms / 1000;
  snprintf(output, sizeof(output), "%02lu:%02lu", seconds / 60, seconds % 60);
  return String(output);
}

void drawDisplay(uint32_t nowMs) {
  if (GameEngine::elapsed(nowMs, lastDisplayMs) < 100) return;
  lastDisplayMs = nowMs;
  display.fillScreen(TFT_BLACK);
  display.setTextDatum(TL_DATUM);
  display.setTextColor(TFT_WHITE, TFT_BLACK);
  display.setTextFont(4);
  display.drawString(String("TORRE ") + static_cast<char>('A' + TOWER_ID), 18, 12);
  display.setTextDatum(TR_DATUM);
  display.setTextFont(2);
  const uint32_t remaining = game.config().matchDurationMs > game.matchElapsedMs() ? game.config().matchDurationMs - game.matchElapsedMs() : 0;
  display.drawString(String("PARTIDA ") + formatTime(remaining), 462, 18);

  display.fillRoundRect(14, 55, 452, 74, 8, teamColor(game.owner()));
  display.setTextDatum(MC_DATUM);
  display.setTextFont(4);
  display.setTextColor(TFT_BLACK, teamColor(game.owner()));
  String owner = game.secured() ? String("ASEGURADA ") + teamName(game.pointWinner()) : String("CONTROL: ") + teamName(game.owner());
  display.drawString(owner, 240, 92);

  display.setTextDatum(TL_DATUM);
  display.setTextFont(4);
  display.setTextColor(TFT_YELLOW, TFT_BLACK);
  display.drawString(String("AMARILLO  ") + formatTime(game.yellowMs()), 25, 150);
  display.setTextColor(display.color565(255, 45, 140), TFT_BLACK);
  display.drawString(String("ROSA      ") + formatTime(game.pinkMs()), 25, 190);

  if (game.capturingTeam() != Team::Neutral) {
    display.drawRect(20, 235, 440, 22, TFT_WHITE);
    const uint16_t width = game.capturePermille(nowMs) * 436 / 1000;
    display.fillRect(22, 237, width, 18, teamColor(game.capturingTeam()));
  }

  const uint8_t other = TOWER_ID == 0 ? 1 : 0;
  display.setTextFont(2);
  display.setTextColor(TFT_WHITE, TFT_BLACK);
  String remoteLine = String("TORRE ") + static_cast<char>('A' + other) + ": ";
  if (network.isStale(other, nowMs)) remoteLine += "SIN ENLACE";
  else {
    const auto &remote = network.remote(other).state;
    remoteLine += teamName(static_cast<Team>(remote.owner));
    remoteLine += "  A "; remoteLine += formatTime(remote.yellowMs);
    remoteLine += "  R "; remoteLine += formatTime(remote.pinkMs);
  }
  display.drawString(remoteLine, 20, 282);
}

void setOutputs(uint32_t nowMs) {
  Team visible = game.owner();
  bool on = true;
  if (game.capturingTeam() != Team::Neutral) {
    visible = game.capturingTeam();
    on = (nowMs / 150) % 2;
  } else if (game.matchState() == MatchState::Paused) {
    visible = Team::Neutral;
    on = (nowMs / 500) % 2;
  }
  digitalWrite(PIN_LED_R, on && visible == Team::Pink);
  digitalWrite(PIN_LED_G, on && visible == Team::Yellow);
  digitalWrite(PIN_LED_B, game.matchState() == MatchState::Paused && on);
  digitalWrite(PIN_LED_W, on && visible == Team::Neutral && game.matchState() != MatchState::Paused);

  bool sound = false;
  if (game.capturingTeam() != Team::Neutral) sound = (nowMs % 500) < 80;
  if (static_cast<int32_t>(soundSignalUntilMs - nowMs) > 0) sound = (nowMs % 350) < 180;
  if (yellowButton.pressed() && pinkButton.pressed()) sound = (nowMs % 800) < 100;
  digitalWrite(PIN_SOUNDER, sound);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(100);
  Wire.begin(1, 2);
  yellowButton.begin();
  pinkButton.begin();
  pinMode(PIN_LED_R, OUTPUT); pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_B, OUTPUT); pinMode(PIN_LED_W, OUTPUT);
  pinMode(PIN_SOUNDER, OUTPUT);
  display.init(); display.setRotation(1); display.fillScreen(TFT_BLACK);
  const uint32_t now = millis();
  game.begin(now);
  store.begin();
  GameSnapshot snapshot;
  if (store.load(snapshot)) game.restore(snapshot, now);
  network.begin(queueCommand);
  Serial.printf("DOMINATION TOWER %c READY MAC %s FRAM %s\n", 'A' + TOWER_ID,
                WiFi.macAddress().c_str(), store.framAvailable() ? "YES" : "NO");
}

void loop() {
  const uint32_t now = millis();
  network.pollSerial();
  executeScheduled(now);
  yellowButton.update(now); pinkButton.update(now);
  game.update(now, yellowButton.pressed(), pinkButton.pressed());
  if (!previousSecured && game.secured()) soundSignalUntilMs = now + 2500;
  previousSecured = game.secured();
  setOutputs(now);
  drawDisplay(now);

  if (GameEngine::elapsed(now, lastBroadcastMs) >= kStateBroadcastMs) {
    lastBroadcastMs = now;
    network.sendState(game, now, game.capturePermille(now));
  }
  const uint32_t saveInterval = store.framAvailable() ? kFramCheckpointMs : kFlashCheckpointMs;
  if (game.dirty() || GameEngine::elapsed(now, lastSaveMs) >= saveInterval) {
    const bool forceFlash = game.dirty() || GameEngine::elapsed(now, lastSaveMs) >= kFlashCheckpointMs;
    store.save(game.snapshot(now), forceFlash);
    game.clearDirty();
    lastSaveMs = now;
  }
  delay(2);
}
