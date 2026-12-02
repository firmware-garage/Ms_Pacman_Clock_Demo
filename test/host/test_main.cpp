// Host tests: run with `make` in this folder. They use the same scenes_data.h,
// scene_codec.h and player.cpp that go into the firmware.
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include "../../src/scene_codec.h"
#include "../../src/player.h"
#include "expected.h"

static int passed = 0, failed = 0;
#define CHECK(cond, ...)                                   \
  do {                                                     \
    if (cond) passed++;                                    \
    else { failed++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
  } while (0)

static uint32_t crc32(const uint8_t *p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
  }
  return ~c;
}

static void testTables() {
  CHECK(SCENE_COUNT == 17, "expected 17 scenes (14 gags + 3 clock screens), got %d", SCENE_COUNT);
  CHECK(sizeof(EXPECTED_CRC) / 4 == SCENE_FRAME_COUNT, "CRC table size mismatch");
  CHECK(SCENE_PALETTE[0][0] == 0 && SCENE_PALETTE[0][1] == 0 && SCENE_PALETTE[0][2] == 0, "index 0 must be black");
  std::set<std::string> keys;
  uint16_t expectFirst = 0;
  for (int s = 0; s < SCENE_COUNT; s++) {
    const SceneInfo &si = SCENE_INFO[s];
    CHECK(si.firstFrame == expectFirst, "scene %d frames not contiguous", s);
    expectFirst += si.frameCount;
    CHECK(keys.insert(si.key).second, "duplicate key %s", si.key);
    CHECK(!strchr(si.title, '"') && !strchr(si.title, '\\'), "title not JSON-safe: %s", si.title);
    uint32_t sum = 0;
    for (int f = 0; f < si.frameCount; f++) {
      uint16_t h = SCENE_FRAMES[si.firstFrame + f].holdMs;
      CHECK(h > 0 && h % SCENE_TICK_MS == 0, "scene %s frame %d hold %u", si.key, f, h);
      sum += h;
    }
    CHECK(sum == si.totalMs, "scene %s total %u != %u", si.key, sum, si.totalMs);
    // requirements note: cutscenes 5 to 8 s, boot about 10 s, kill screen finale about 12 s
    uint32_t lo = 5000, hi = 8000;
    if (si.kind == KIND_BOOT) { lo = 9000; hi = 11000; }
    if (si.kind == KIND_FINALE) { lo = 11000; hi = 13000; }
    if (si.kind == KIND_FONT) { lo = 2000; hi = 8000; }
    CHECK(si.totalMs >= lo && si.totalMs <= hi, "scene %s (%s) runs %u ms", si.key, scene::kindName(si.kind), si.totalMs);
  }
  CHECK(expectFirst == SCENE_FRAME_COUNT, "frame count mismatch");
}

static void testDecode() {
  uint8_t buf[scene::PIXELS + 16];
  uint32_t lastEnd = 0;
  int bad = 0, crcBad = 0, rangeBad = 0;
  for (int i = 0; i < SCENE_FRAME_COUNT; i++) {
    const SceneFrame &f = SCENE_FRAMES[i];
    if (f.offset != lastEnd) rangeBad++;
    lastEnd = f.offset + f.length;
    memset(buf, 0xEE, sizeof buf);
    int n = scene::decodeRle(SCENE_RLE + f.offset, f.length, buf, scene::PIXELS);
    // every frame must cover the 64x32 panel exactly: no short frame, no spill
    if (n != scene::PIXELS || buf[scene::PIXELS] != 0xEE) { bad++; continue; }
    if (crc32(buf, scene::PIXELS) != EXPECTED_CRC[i]) crcBad++;
  }
  CHECK(bad == 0, "%d frames did not decode to exactly 2048 pixels", bad);
  CHECK(crcBad == 0, "%d frames differ from the generator's pixels", crcBad);
  CHECK(rangeBad == 0 && lastEnd == SCENE_RLE_BYTES, "RLE stream has gaps or overlaps");

  // malformed input is refused rather than written past the buffer
  const uint8_t zeroRun[] = {0, 1};
  const uint8_t badIdx[] = {5, 250};
  const uint8_t spill[] = {255, 0, 255, 0};
  CHECK(scene::decodeRle(zeroRun, 2, buf, 100) == -1, "zero run accepted");
  CHECK(scene::decodeRle(badIdx, 2, buf, 100) == -1, "bad palette index accepted");
  CHECK(scene::decodeRle(spill, 4, buf, 300) == -1, "overflow accepted");
  CHECK(scene::decodeRle(zeroRun, 1, buf, 100) == -1, "odd length accepted");
}

static void testOverlay() {
  uint8_t buf[scene::PIXELS];
  memset(buf, 0, sizeof buf);
  int end = scene::drawText(buf, "10:30", CORNER_X, CORNER_Y, CORNER_COLOR_INDEX);
  CHECK(end - 1 <= scene::W, "corner clock runs off the panel (ends at %d)", end - 1);
  int lit = 0, outside = 0;
  for (int y = 0; y < scene::H; y++)
    for (int x = 0; x < scene::W; x++)
      if (buf[y * scene::W + x]) {
        lit++;
        if (x < CORNER_X || x > CORNER_X + 18 || y < CORNER_Y || y > CORNER_Y + 4) outside++;
      }
  CHECK(lit == 44, "10:30 should light 44 pixels, lit %d", lit);  // 1=8 0=12 :=2 3=10 0=12
  CHECK(outside == 0, "corner text outside its box");
  // longest string the boot screen shows must fit
  CHECK(scene::textWidth("192.168.100.200") <= scene::W, "IP text too wide");
  CHECK(scene::findGlyph('.') && scene::findGlyph(':') && scene::findGlyph('a'), "missing glyphs");
  // clipping: drawing off-panel must not write anywhere
  memset(buf, 0, sizeof buf);
  scene::drawText(buf, "88888888", 60, 30, 1);
  scene::drawText(buf, "8", -10, -10, 1);
  int c = 0;
  for (int i = 0; i < scene::PIXELS; i++) c += buf[i] != 0;
  CHECK(c > 0 && c < 20, "clipping wrote %d pixels", c);
}

// Plays a scene in 1 ms steps and checks each frame change lands on the exact
// cumulative hold time.
static void testTiming(uint8_t s, uint16_t speed) {
  Player p;
  p.setLoop(false);
  p.select(s);
  p.setSpeed(speed);
  const SceneInfo &si = SCENE_INFO[s];
  uint32_t t = 0, nextChange = 0, cumScaled = 0;  // ms*100, same units as the player
  int wrong = 0;
  for (uint16_t f = 0; f < si.frameCount; f++) {
    cumScaled += (uint32_t)SCENE_FRAMES[si.firstFrame + f].holdMs * 10000u / speed;
    nextChange = (cumScaled + 99) / 100;  // first whole ms at or past the boundary
    while (true) {
      bool ch = p.update(1);
      t++;
      if (ch) break;
      if (t > nextChange + 2) { wrong++; break; }
    }
    // no drift: the remainder carries into the next frame, so 400% (12.5 ms) stays on time
    if (t != nextChange) wrong++;
    if (!p.playing()) break;
  }
  CHECK(wrong == 0, "scene %d at %u%%: %d frame changes off schedule", s, speed, wrong);
  CHECK(!p.playing() && p.frame() == si.frameCount - 1, "scene %d did not stop on its last frame", s);
}

static void testPlayerModes() {
  Player p;
  // loop: after one full pass we're back at frame 0 of the same scene
  p.select(3);
  p.update(SCENE_INFO[3].totalMs);
  CHECK(p.scene() == 3 && p.frame() == 0 && p.playing(), "loop did not wrap (scene %d frame %d)", p.scene(), p.frame());
  // cycle: rolls into the next scene, and the last scene -> 1
  p.setCycle(true);
  p.select(SCENE_COUNT - 1);
  p.update(SCENE_INFO[SCENE_COUNT - 1].totalMs);
  CHECK(p.scene() == 0 && p.frame() == 0, "cycle did not wrap %d -> 1", SCENE_COUNT);
  // cycle passes through every clock screen in order: 14 -> 15 -> 16 -> 17
  for (int s = 13; s < SCENE_COUNT - 1; s++) {
    p.select(s);
    p.update(SCENE_INFO[s].totalMs);
    CHECK(p.scene() == s + 1 && p.frame() == 0, "cycle did not go %d -> %d", s + 1, s + 2);
  }
  uint32_t all = 0;
  for (int s = 0; s < SCENE_COUNT; s++) all += SCENE_INFO[s].totalMs;
  p.select(0);
  p.update(all - 1);
  CHECK(p.scene() == SCENE_COUNT - 1, "cycle through all %d ended on scene %d", SCENE_COUNT, p.scene());
  p.update(1);
  CHECK(p.scene() == 0 && p.frame() == 0, "cycle did not come back to scene 1");
  // step pauses and wraps both ways
  p.setCycle(false);
  p.select(5);
  p.step(-1);
  CHECK(!p.playing() && p.frame() == SCENE_INFO[5].frameCount - 1, "step back did not wrap");
  p.step(1);
  CHECK(p.frame() == 0, "step forward did not wrap");
  CHECK(!p.update(100000), "paused player advanced");
  // a big stall catches up without losing time
  p.select(2);
  p.update(SCENE_INFO[2].totalMs / 2);
  uint32_t e = p.sceneElapsedMs();
  CHECK(e == SCENE_INFO[2].totalMs / 2, "elapsed %u after a %u ms stall", e, SCENE_INFO[2].totalMs / 2);
  // speed change mid-frame keeps the position
  p.setSpeed(50);
  CHECK(p.sceneElapsedMs() + 1 >= e && p.sceneElapsedMs() <= e + 1, "speed change moved the position");
  p.setSpeed(1);
  CHECK(p.speedPct() == 10, "speed not clamped low");
  p.setSpeed(9999);
  CHECK(p.speedPct() == 400, "speed not clamped high");
  p.select(200);
  CHECK(p.scene() == 0, "out-of-range scene accepted");
}

// The three clock screens (scenes 15-17): kinds, corner flag, levels, font pages, glyph set.
static void testClockScreens() {
  int byKind[KIND_COUNT] = {0};
  for (int s = 0; s < SCENE_COUNT; s++) {
    const SceneInfo &si = SCENE_INFO[s];
    CHECK(si.kind < KIND_COUNT, "scene %s kind %u", si.key, si.kind);
    if (si.kind >= KIND_COUNT) continue;
    byKind[si.kind]++;
    if (si.kind == KIND_GAG) {
      CHECK(s < 14, "gag %s after the clock screens", si.key);
      for (int f = 0; f < si.frameCount; f++)
        CHECK(SCENE_FRAMES[si.firstFrame + f].level == 255, "gag %s frame %d dimmed", si.key, f);
    } else {
      CHECK(si.corner == 0, "clock screen %s must not get the corner clock", si.key);
    }
  }
  CHECK(byKind[KIND_GAG] == 14 && byKind[KIND_BOOT] == 1 && byKind[KIND_FINALE] == 1 && byKind[KIND_FONT] == 1,
        "kinds %d/%d/%d/%d", byKind[0], byKind[1], byKind[2], byKind[3]);
  CHECK(SCENE_INFO[14].kind == KIND_BOOT && SCENE_INFO[15].kind == KIND_FINALE && SCENE_INFO[16].kind == KIND_FONT,
        "clock screens out of order");
  // boot: starts at full level, the 7:45 ramp only rises, ends at full daytime level
  const SceneInfo &b = SCENE_INFO[14];
  uint8_t prev = 0; int fall = 0, minLv = 255;
  bool inRamp = false;
  for (int f = 0; f < b.frameCount; f++) {
    uint8_t lv = SCENE_FRAMES[b.firstFrame + f].level;
    if (lv < 255) inRamp = true;
    if (inRamp && lv < prev) fall++;
    if (inRamp) prev = lv;
    if (lv < minLv) minLv = lv;
  }
  CHECK(fall == 0, "boot brightness ramp falls %d times", fall);
  CHECK(minLv >= 64 && minLv <= 90, "boot ramp starts at level %d, expected about 30%%", minLv);
  CHECK(SCENE_FRAMES[b.firstFrame + b.frameCount - 1].level == 255, "boot does not end at daytime level");
  // finale: ends on the dim evening clock (28%) and the last frame is held
  const SceneInfo &k = SCENE_INFO[15];
  const SceneFrame &kl = SCENE_FRAMES[k.firstFrame + k.frameCount - 1];
  CHECK(kl.level == 71, "finale ends at level %u, expected 71 (28%%)", kl.level);
  CHECK(kl.holdMs >= 500, "evening clock held only %u ms", kl.holdMs);
  // font: static pages, each up long enough to read
  const SceneInfo &fs = SCENE_INFO[16];
  CHECK(fs.frameCount >= 3, "font screen has %u pages", fs.frameCount);
  for (int f = 0; f < fs.frameCount; f++) {
    const SceneFrame &fr = SCENE_FRAMES[fs.firstFrame + f];
    CHECK(fr.holdMs >= 2000 && fr.level == 255, "font page %d hold %u level %u", f, fr.holdMs, fr.level);
  }
  // the 3x5 font holds every character the clock screens use
  const char *need = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:.-! ";
  for (const char *c = need; *c; c++) CHECK(scene::findGlyph(*c), "3x5 font missing '%c'", *c);
  // level math
  CHECK(scene::applyLevel(200, 255) == 200 && scene::applyLevel(255, 0) == 0 && scene::applyLevel(255, 71) == 71 &&
        scene::applyLevel(255, 128) == 128 && scene::applyLevel(100, 128) == 50, "applyLevel rounding");
  // the palette test pattern shows 32 swatches
  CHECK(SCENE_PALETTE_SIZE <= 32, "palette has %d colours, the palette pattern shows 32", SCENE_PALETTE_SIZE);
}

int main() {
  testTables();
  testClockScreens();
  testDecode();
  testOverlay();
  const uint16_t speeds[] = {25, 50, 100, 200, 400};
  for (int s = 0; s < SCENE_COUNT; s++)
    for (uint16_t sp : speeds) testTiming(s, sp);
  testPlayerModes();
  printf("%d checks passed, %d failed\n", passed, failed);
  for (int s = 0; s < SCENE_COUNT; s++)
    printf("  %2d %-16s %3u frames  %5.2f s\n", s + 1, SCENE_INFO[s].key, SCENE_INFO[s].frameCount,
           SCENE_INFO[s].totalMs / 1000.0);
  printf("  RLE %u bytes for %u stored frames (raw would be %u)\n", SCENE_RLE_BYTES, SCENE_FRAME_COUNT,
         SCENE_FRAME_COUNT * 2048);
  return failed ? 1 : 0;
}
