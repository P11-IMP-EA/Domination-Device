#pragma once

#include <Arduino.h>
#include "protocol.h"

namespace domination {

struct GameConfig {
  uint32_t captureMs = 5000;
  uint32_t pointWinMs = 600000;
  uint32_t matchDurationMs = 1200000;
  uint8_t activeTowerMask = 0x03;

  GameConfig() = default;
  GameConfig(uint32_t capture, uint32_t pointWin, uint32_t matchDuration, uint8_t mask)
      : captureMs(capture), pointWinMs(pointWin), matchDurationMs(matchDuration), activeTowerMask(mask) {}
};

struct GameSnapshot {
  uint32_t marker = 0x47414D45;
  uint32_t sessionId = 0;
  uint32_t yellowMs = 0;
  uint32_t pinkMs = 0;
  uint32_t matchElapsedMs = 0;
  uint32_t captureStartedAtMs = 0;
  uint32_t savedAtMs = 0;
  GameConfig config{};
  MatchState matchState = MatchState::Waiting;
  Team owner = Team::Neutral;
  Team pointWinner = Team::Neutral;
  Team capturingTeam = Team::Neutral;
  bool secured = false;
  uint8_t reserved[3]{};
  uint32_t crc = 0;
};

class GameEngine {
 public:
  void begin(uint32_t nowMs) {
    lastTickMs_ = nowMs;
    initialized_ = true;
  }

  void configure(const GameConfig &config) { config_ = config; }
  const GameConfig &config() const { return config_; }

  void reset(uint32_t nowMs, uint32_t sessionId = 0) {
    sessionId_ = sessionId;
    matchState_ = MatchState::Waiting;
    owner_ = Team::Neutral;
    pointWinner_ = Team::Neutral;
    capturingTeam_ = Team::Neutral;
    secured_ = false;
    yellowMs_ = pinkMs_ = matchElapsedMs_ = captureStartedAtMs_ = 0;
    lastTickMs_ = nowMs;
    dirty_ = true;
  }

  void start(uint32_t nowMs, uint32_t sessionId) {
    reset(nowMs, sessionId);
    matchState_ = MatchState::Active;
    dirty_ = true;
  }

  void pause(uint32_t nowMs) {
    tickTime(nowMs);
    if (matchState_ == MatchState::Active) {
      matchState_ = MatchState::Paused;
      cancelCapture();
      dirty_ = true;
    }
  }

  void resume(uint32_t nowMs) {
    lastTickMs_ = nowMs;
    if (matchState_ == MatchState::Paused) {
      matchState_ = MatchState::Active;
      dirty_ = true;
    }
  }

  void finish(uint32_t nowMs) {
    tickTime(nowMs);
    matchState_ = MatchState::Finished;
    cancelCapture();
    awardAtTimeout();
    dirty_ = true;
  }

  void update(uint32_t nowMs, bool yellowPressed, bool pinkPressed) {
    if (!initialized_) begin(nowMs);
    tickTime(nowMs);

    if (matchState_ != MatchState::Active) {
      cancelCapture();
      return;
    }

    if (matchElapsedMs_ >= config_.matchDurationMs) {
      matchState_ = MatchState::Finished;
      cancelCapture();
      awardAtTimeout();
      dirty_ = true;
      return;
    }

    if (secured_) {
      cancelCapture();
      return;
    }

    if (yellowPressed == pinkPressed) {
      cancelCapture();
      return;
    }

    const Team requested = yellowPressed ? Team::Yellow : Team::Pink;
    if (requested == owner_) {
      cancelCapture();
      return;
    }

    if (capturingTeam_ != requested) {
      capturingTeam_ = requested;
      captureStartedAtMs_ = nowMs;
      dirty_ = true;
      return;
    }

    if (elapsed(nowMs, captureStartedAtMs_) >= config_.captureMs) {
      owner_ = requested;
      cancelCapture();
      dirty_ = true;
    }
  }

  void setOwner(Team team) {
    if (secured_) return;
    owner_ = team;
    cancelCapture();
    dirty_ = true;
  }

  void setTimes(uint32_t yellowMs, uint32_t pinkMs) {
    yellowMs_ = min(yellowMs, config_.pointWinMs);
    pinkMs_ = min(pinkMs, config_.pointWinMs);
    evaluateSecured();
    dirty_ = true;
  }

  uint16_t capturePermille(uint32_t nowMs) const {
    if (capturingTeam_ == Team::Neutral || config_.captureMs == 0) return 0;
    return static_cast<uint16_t>(min<uint32_t>(1000, elapsed(nowMs, captureStartedAtMs_) * 1000u / config_.captureMs));
  }

  GameSnapshot snapshot(uint32_t nowMs) const {
    GameSnapshot value;
    value.sessionId = sessionId_;
    value.yellowMs = yellowMs_;
    value.pinkMs = pinkMs_;
    value.matchElapsedMs = matchElapsedMs_;
    value.captureStartedAtMs = captureStartedAtMs_;
    value.savedAtMs = nowMs;
    value.config = config_;
    value.matchState = matchState_;
    value.owner = owner_;
    value.pointWinner = pointWinner_;
    value.capturingTeam = Team::Neutral;
    value.secured = secured_;
    value.crc = 0;
    value.crc = crc32(reinterpret_cast<const uint8_t *>(&value), sizeof(value));
    return value;
  }

  bool restore(const GameSnapshot &snapshot, uint32_t nowMs) {
    if (snapshot.marker != 0x47414D45) return false;
    GameSnapshot copy = snapshot;
    const uint32_t expected = copy.crc;
    copy.crc = 0;
    if (expected != crc32(reinterpret_cast<const uint8_t *>(&copy), sizeof(copy))) return false;
    sessionId_ = snapshot.sessionId;
    yellowMs_ = snapshot.yellowMs;
    pinkMs_ = snapshot.pinkMs;
    matchElapsedMs_ = snapshot.matchElapsedMs;
    config_ = snapshot.config;
    matchState_ = snapshot.matchState == MatchState::Active ? MatchState::Paused : snapshot.matchState;
    owner_ = snapshot.owner;
    pointWinner_ = snapshot.pointWinner;
    capturingTeam_ = Team::Neutral;
    secured_ = snapshot.secured;
    lastTickMs_ = nowMs;
    initialized_ = true;
    dirty_ = false;
    return true;
  }

  static uint32_t elapsed(uint32_t now, uint32_t before) { return now - before; }

  MatchState matchState() const { return matchState_; }
  Team owner() const { return owner_; }
  Team pointWinner() const { return pointWinner_; }
  Team capturingTeam() const { return capturingTeam_; }
  uint32_t yellowMs() const { return yellowMs_; }
  uint32_t pinkMs() const { return pinkMs_; }
  uint32_t matchElapsedMs() const { return matchElapsedMs_; }
  uint32_t sessionId() const { return sessionId_; }
  bool secured() const { return secured_; }
  bool dirty() const { return dirty_; }
  void clearDirty() { dirty_ = false; }

 private:
  void tickTime(uint32_t nowMs) {
    const uint32_t delta = elapsed(nowMs, lastTickMs_);
    lastTickMs_ = nowMs;
    if (matchState_ != MatchState::Active) return;
    matchElapsedMs_ = min(config_.matchDurationMs, matchElapsedMs_ + delta);
    if (secured_) return;
    if (owner_ == Team::Yellow) yellowMs_ = min(config_.pointWinMs, yellowMs_ + delta);
    if (owner_ == Team::Pink) pinkMs_ = min(config_.pointWinMs, pinkMs_ + delta);
    evaluateSecured();
  }

  void evaluateSecured() {
    if (yellowMs_ >= config_.pointWinMs) {
      yellowMs_ = config_.pointWinMs;
      secured_ = true;
      pointWinner_ = Team::Yellow;
      owner_ = Team::Yellow;
      cancelCapture();
      dirty_ = true;
    } else if (pinkMs_ >= config_.pointWinMs) {
      pinkMs_ = config_.pointWinMs;
      secured_ = true;
      pointWinner_ = Team::Pink;
      owner_ = Team::Pink;
      cancelCapture();
      dirty_ = true;
    }
  }

  void awardAtTimeout() {
    if (secured_) return;
    if (yellowMs_ > pinkMs_) pointWinner_ = Team::Yellow;
    else if (pinkMs_ > yellowMs_) pointWinner_ = Team::Pink;
    else pointWinner_ = Team::Neutral;
  }

  void cancelCapture() {
    if (capturingTeam_ != Team::Neutral) dirty_ = true;
    capturingTeam_ = Team::Neutral;
    captureStartedAtMs_ = 0;
  }

  GameConfig config_{};
  MatchState matchState_ = MatchState::Waiting;
  Team owner_ = Team::Neutral;
  Team pointWinner_ = Team::Neutral;
  Team capturingTeam_ = Team::Neutral;
  bool secured_ = false;
  bool initialized_ = false;
  bool dirty_ = false;
  uint32_t sessionId_ = 0;
  uint32_t yellowMs_ = 0;
  uint32_t pinkMs_ = 0;
  uint32_t matchElapsedMs_ = 0;
  uint32_t captureStartedAtMs_ = 0;
  uint32_t lastTickMs_ = 0;
};

}  // namespace domination
