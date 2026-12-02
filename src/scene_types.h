// Plain data types shared by the generated scene table, the firmware and the host tests.
#pragma once
#include <stdint.h>

struct SceneFrame {
  uint32_t offset;   // byte offset of this frame's RLE data in SCENE_RLE
  uint16_t length;   // RLE bytes (pairs of run, palette index)
  uint16_t holdMs;   // how long the frame stays up at 100% speed (multiple of 50 ms)
  uint8_t level;     // 0-255 scale for the whole frame: fades and the 7:45 brightness ramp. 255 = as drawn
};

struct SceneInfo {
  const char *key;      // short id used by the web API
  const char *title;    // what the web page shows
  uint16_t firstFrame;  // index into SCENE_FRAMES
  uint16_t frameCount;
  uint32_t totalMs;
  uint8_t corner;       // 1 = draw the corner clock over this scene
  uint8_t kind;         // SceneKind
};

enum SceneKind : uint8_t {
  KIND_GAG = 0,     // cutscene in the sprite row, 5-8 s, corner clock on
  KIND_BOOT = 1,    // 7:45 start-of-day boot sequence, about 10 s
  KIND_FINALE = 2,  // 4:00 level 256 kill screen finale, about 12 s
  KIND_FONT = 3,    // static font check pages
  KIND_COUNT
};

struct Glyph3x5 {
  char ch;
  uint8_t rows[5];  // bit 2 = left column, bit 0 = right column
};
