#include "player.h"

static const SceneFrame &frameAt(uint8_t s, uint16_t f) {
  return SCENE_FRAMES[SCENE_INFO[s].firstFrame + f];
}

uint32_t Player::holdScaled() const {
  // hold * 100 / speed, kept in units of ms*100 so 33% or 150% never drift
  return (uint32_t)frameAt(scene_, frame_).holdMs * 10000u / speedPct_;
}

uint32_t Player::sceneElapsedMs() const {
  uint32_t t = 0;
  for (uint16_t i = 0; i < frame_; i++) t += frameAt(scene_, i).holdMs;
  return t + (uint32_t)((uint64_t)acc_ * speedPct_ / 10000u);
}

void Player::select(uint8_t s) {
  scene_ = s < SCENE_COUNT ? s : 0;
  frame_ = 0;
  acc_ = 0;
  playing_ = true;
}

void Player::setPlaying(bool p) { playing_ = p; }

void Player::setSpeed(uint16_t pct) {
  if (pct < 10) pct = 10;
  if (pct > 400) pct = 400;
  // keep the same fraction of the current frame done
  uint32_t oldHold = holdScaled();
  uint32_t frac = oldHold ? (uint32_t)((uint64_t)acc_ * 1000 / oldHold) : 0;
  speedPct_ = pct;
  acc_ = (uint32_t)((uint64_t)holdScaled() * frac / 1000);
}

void Player::step(int dir) {
  playing_ = false;
  acc_ = 0;
  uint16_t n = SCENE_INFO[scene_].frameCount;
  if (dir > 0) frame_ = (frame_ + 1) % n;
  else if (dir < 0) frame_ = (frame_ + n - 1) % n;
}

void Player::advance() {
  acc_ -= holdScaled();
  if (frame_ + 1 < SCENE_INFO[scene_].frameCount) {
    frame_++;
  } else if (cycle_) {
    scene_ = (scene_ + 1) % SCENE_COUNT;
    frame_ = 0;
  } else if (loop_) {
    frame_ = 0;
  } else {
    playing_ = false;  // stop on the last frame so it stays up for inspection
    acc_ = 0;
  }
}

bool Player::update(uint32_t dtMs) {
  if (!playing_) return false;
  bool changed = false;
  acc_ += dtMs * 100u;
  // a long stall (web flash write, debugger) can owe several frames: catch up
  // without drawing each one, so timing stays locked to the wall clock
  while (playing_ && acc_ >= holdScaled()) {
    advance();
    changed = true;
  }
  return changed;
}
