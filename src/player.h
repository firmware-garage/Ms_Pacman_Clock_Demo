// Scene playback state machine. No Arduino calls: the display task feeds it
// elapsed milliseconds, and the host tests drive it the same way.
#pragma once
#include <stdint.h>
#include "scenes_data.h"

class Player {
 public:
  // Frame position inside the current scene, 0-based.
  uint8_t scene() const { return scene_; }
  uint16_t frame() const { return frame_; }
  uint16_t globalFrame() const { return SCENE_INFO[scene_].firstFrame + frame_; }
  uint32_t sceneElapsedMs() const;  // scene time at 100% speed, for the web page
  bool playing() const { return playing_; }
  bool loop() const { return loop_; }
  bool cycle() const { return cycle_; }
  uint16_t speedPct() const { return speedPct_; }

  void select(uint8_t s);           // jump to frame 0 of scene s and play
  void restart() { select(scene_); }
  void setPlaying(bool p);
  void setLoop(bool l) { loop_ = l; }
  void setCycle(bool c) { cycle_ = c; }
  void setSpeed(uint16_t pct);      // clamped 10..400
  void step(int dir);               // pause, then one stored frame back or forward (wraps)

  // Advances by dt real milliseconds. Returns true if the frame on screen changed.
  bool update(uint32_t dtMs);

 private:
  uint32_t holdScaled() const;      // current frame's hold at the current speed, in ms*100
  void advance();
  uint8_t scene_ = 0;
  uint16_t frame_ = 0;
  uint32_t acc_ = 0;                // time spent on this frame, in ms*100 (keeps speed math exact)
  bool playing_ = true, loop_ = true, cycle_ = false;
  uint16_t speedPct_ = 100;
};
