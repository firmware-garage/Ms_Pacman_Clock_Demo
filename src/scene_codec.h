// Frame decode and small-text overlay. Header-only and Arduino-free so the
// host tests run exactly the code the S3 runs.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "scenes_data.h"

namespace scene {

constexpr int W = 64;
constexpr int H = 32;
constexpr int PIXELS = W * H;

// Decodes (run, index) pairs into out[]. Returns pixels written, or -1 if the
// data is malformed: a zero run, an index past the palette, an odd byte count,
// or a frame that would spill past the buffer.
inline int decodeRle(const uint8_t *src, size_t len, uint8_t *out, int cap) {
  if (len & 1) return -1;
  int n = 0;
  for (size_t i = 0; i < len; i += 2) {
    uint8_t run = src[i], idx = src[i + 1];
    if (run == 0 || idx >= SCENE_PALETTE_SIZE || n + run > cap) return -1;
    memset(out + n, idx, run);
    n += run;
  }
  return n;
}

inline bool decodeFrame(uint16_t globalFrame, uint8_t *out) {
  if (globalFrame >= SCENE_FRAME_COUNT) return false;
  const SceneFrame &f = SCENE_FRAMES[globalFrame];
  return decodeRle(SCENE_RLE + f.offset, f.length, out, PIXELS) == PIXELS;
}

// Applies a frame's level (0-255) to one colour channel, rounded. 255 leaves it unchanged.
inline uint8_t applyLevel(uint8_t c, uint8_t level) {
  return level == 255 ? c : (uint8_t)((c * level + 127) / 255);
}

inline const char *kindName(uint8_t k) {
  static const char *const names[KIND_COUNT] = {"gag", "boot", "finale", "font"};
  return k < KIND_COUNT ? names[k] : "?";
}

inline const Glyph3x5 *findGlyph(char c) {
  if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
  for (int i = 0; i < FONT_3X5_COUNT; i++)
    if (FONT_3X5[i].ch == c) return &FONT_3X5[i];
  return nullptr;
}

// Draws text in the 3x5 font into an index buffer, clipped to the panel.
// Unknown characters advance like a space. Returns the x after the text.
inline int drawText(uint8_t *buf, const char *s, int x, int y, uint8_t colorIdx) {
  for (; *s; s++, x += 4) {
    const Glyph3x5 *g = findGlyph(*s);
    if (!g) continue;
    for (int r = 0; r < 5; r++)
      for (int q = 0; q < 3; q++)
        if (g->rows[r] & (4 >> q)) {
          int xx = x + q, yy = y + r;
          if (xx >= 0 && xx < W && yy >= 0 && yy < H) buf[yy * W + xx] = colorIdx;
        }
  }
  return x;
}

inline int textWidth(const char *s) { int n = (int)strlen(s); return n ? n * 4 - 1 : 0; }

}  // namespace scene
