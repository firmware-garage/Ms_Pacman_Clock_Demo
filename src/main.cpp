// Ms. Pac-Man gag cutscene screen test.
// ESP32-S3 N16R8, one 64x32 HUB75 panel, web page to pick and control scenes.
//
// Task layout (why the panel never glitches from Wi-Fi):
//   - The panel refresh itself is hardware: LCD_CAM + GDMA stream the frame
//     buffer to the HUB75 pins with no CPU involvement and no interrupts per row.
//     Nothing Wi-Fi does can stall it.
//   - displayTask (core 1, priority 5) is the only code that touches the panel:
//     it advances the player, draws the next frame into the back buffer and flips.
//   - Wi-Fi runs on core 0 (Arduino default), and webTask is pinned there too.
//     The web side never draws; it posts commands to a queue and reads a state
//     snapshot, so a slow phone can't hold up a frame.
#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>

#include "panel_config.h"
#include "pins.h"
#include "player.h"
#include "scene_codec.h"
#include "web_ui.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h not found: building with secrets.example.h (AP only, default password)"
#include "secrets.example.h"
#endif

#define FW_VERSION "1.1.0"

// ------------------------------------------------------------------ shared state
enum CmdType : uint8_t {
  CMD_SELECT, CMD_PLAY, CMD_PAUSE, CMD_TOGGLE, CMD_STEP, CMD_RESTART, CMD_LOOP, CMD_CYCLE,
  CMD_SPEED, CMD_BRIGHT, CMD_CORNER, CMD_CTIME, CMD_PATTERN
};
struct Cmd {
  CmdType type;
  int32_t value;
  char text[6];
};

enum Pattern : uint8_t { PAT_NONE, PAT_RED, PAT_GREEN, PAT_BLUE, PAT_WHITE, PAT_GRID, PAT_ROWS, PAT_PALETTE, PAT_COUNT };
static const char *PATTERN_NAMES[PAT_COUNT] = {"none", "red", "green", "blue", "white", "grid", "rows", "palette"};

struct Snapshot {
  uint8_t scene;
  uint16_t frame;
  uint16_t frameCount;
  uint16_t holdMs;
  uint32_t elapsedMs;
  bool playing, loop, cycle, corner;
  uint16_t speed;
  uint8_t brightness;
  uint8_t pattern;
  char ctime[6];
  uint32_t drawUs;       // last frame's draw + flip time
  uint32_t maxLateMs;    // worst gap between display-loop passes since playback began
  uint32_t framesDrawn;
};

static QueueHandle_t cmdQueue;
static portMUX_TYPE snapMux = portMUX_INITIALIZER_UNLOCKED;
static Snapshot snap;
static MatrixPanel_I2S_DMA *panel = nullptr;
static char netLine[24] = "";  // shown on the panel at boot
static volatile bool netReady = false;

// ------------------------------------------------------------------ drawing
static uint8_t frameBuf[scene::PIXELS];

static void pushBuffer(const uint8_t *idx, uint8_t level = 255) {
  // Draw every pixel, black included: in double-buffer mode the back buffer
  // still holds the frame from two flips ago, so nothing can be skipped.
  for (int y = 0; y < scene::H; y++) {
    const uint8_t *row = idx + y * scene::W;
    for (int x = 0; x < scene::W; x++) {
      const uint8_t *c = SCENE_PALETTE[row[x]];
      panel->drawPixelRGB888(x, y, scene::applyLevel(c[0], level), scene::applyLevel(c[1], level),
                             scene::applyLevel(c[2], level));
    }
  }
  panel->flipDMABuffer();
}

static void drawPattern(uint8_t p) {
  for (int y = 0; y < scene::H; y++)
    for (int x = 0; x < scene::W; x++) {
      uint8_t r = 0, g = 0, b = 0;
      switch (p) {
        case PAT_RED: r = 255; break;
        case PAT_GREEN: g = 255; break;
        case PAT_BLUE: b = 255; break;
        case PAT_WHITE: r = g = b = 255; break;
        case PAT_GRID:  // border + every 8th line: checks scan type, missing rows, wrong half
          if (x % 8 == 0 || y % 8 == 0 || x == scene::W - 1 || y == scene::H - 1) r = g = b = 200;
          break;
        case PAT_ROWS:  // one lit row per address line pattern: rows 0,1,2,4,8 and 16+
          if (y == 0 || y == 1 || y == 2 || y == 4 || y == 8) r = 255;
          if (y == 16 || y == 17 || y == 18 || y == 20 || y == 24) g = 255;
          if (x == 0) b = 255;
          break;
        case PAT_PALETTE: {  // every scene colour as a swatch, 8 per row of 4x... blocks
          int i = (y / 8) * 8 + x / 8;
          if (i < SCENE_PALETTE_SIZE && x % 8 < 7 && y % 8 < 7) {
            r = SCENE_PALETTE[i][0]; g = SCENE_PALETTE[i][1]; b = SCENE_PALETTE[i][2];
          }
          break;
        }
      }
      panel->drawPixelRGB888(x, y, r, g, b);
    }
  panel->flipDMABuffer();
}

static void drawSceneFrame(const Player &pl, bool corner, const char *ctime) {
  if (!scene::decodeFrame(pl.globalFrame(), frameBuf)) {
    memset(frameBuf, 0, sizeof frameBuf);
    scene::drawText(frameBuf, "BAD FRAME", 14, 13, CORNER_COLOR_INDEX);
  }
  if (corner && SCENE_INFO[pl.scene()].corner) {
    // clear a 1-px moat so a sprite passing behind doesn't merge with the digits
    int w = scene::textWidth(ctime);
    for (int y = CORNER_Y - 1; y <= CORNER_Y + 5; y++)
      for (int x = CORNER_X - 1; x <= CORNER_X + w; x++)
        if (x >= 0 && x < scene::W && y >= 0) frameBuf[y * scene::W + x] = 0;
    scene::drawText(frameBuf, ctime, CORNER_X, CORNER_Y, CORNER_COLOR_INDEX);
  }
  // level: the clock screens' fades and brightness ramp, on top of the panel brightness
  pushBuffer(frameBuf, SCENE_FRAMES[pl.globalFrame()].level);
}

static void drawBootText(const char *l1, const char *l2) {
  memset(frameBuf, 0, sizeof frameBuf);
  scene::drawText(frameBuf, l1, (scene::W - scene::textWidth(l1)) / 2, 8, CORNER_COLOR_INDEX);
  scene::drawText(frameBuf, l2, (scene::W - scene::textWidth(l2)) / 2, 18, CORNER_COLOR_INDEX);
  pushBuffer(frameBuf);
}

// ------------------------------------------------------------------ display task
static void displayTask(void *) {
  Player pl;
  bool corner = true;
  char ctime[6] = "10:30";
  uint8_t bright = BRIGHTNESS_DEFAULT;
  uint8_t pattern = PAT_NONE;
  uint32_t maxLate = 0, drawUs = 0, frames = 0;

  // Boot card: version, then the address to open once Wi-Fi settles.
  drawBootText("MS PAC TEST", "V" FW_VERSION);
  uint32_t t0 = millis();
  while (!netReady && millis() - t0 < 20000) vTaskDelay(pdMS_TO_TICKS(50));
  drawBootText(WiFi.getMode() == WIFI_AP ? "AP" : "IP", netLine);
  vTaskDelay(pdMS_TO_TICKS(4000));

  pl.select(0);
  bool dirty = true;
  int64_t last = esp_timer_get_time();

  for (;;) {
    Cmd c;
    while (xQueueReceive(cmdQueue, &c, 0) == pdTRUE) {
      switch (c.type) {
        case CMD_SELECT: pl.select((uint8_t)c.value); pattern = PAT_NONE; break;
        case CMD_PLAY: pl.setPlaying(true); break;
        case CMD_PAUSE: pl.setPlaying(false); break;
        case CMD_TOGGLE: pl.setPlaying(!pl.playing()); break;
        case CMD_STEP: pl.step(c.value); break;
        case CMD_RESTART: pl.restart(); break;
        case CMD_LOOP: pl.setLoop(c.value); break;
        case CMD_CYCLE: pl.setCycle(c.value); break;
        case CMD_SPEED: pl.setSpeed((uint16_t)c.value); break;
        case CMD_BRIGHT:
          bright = (uint8_t)constrain(c.value, 0, BRIGHTNESS_MAX);
          panel->setBrightness8(bright);
          break;
        case CMD_CORNER: corner = c.value; break;
        case CMD_CTIME: memcpy(ctime, c.text, 6); ctime[5] = 0; break;
        case CMD_PATTERN: pattern = (uint8_t)c.value < PAT_COUNT ? (uint8_t)c.value : PAT_NONE; break;
      }
      dirty = true;
    }

    int64_t now = esp_timer_get_time();
    uint32_t dt = (uint32_t)((now - last) / 1000);
    last += (int64_t)dt * 1000;  // keep the sub-ms remainder, so no drift
    // Worst gap between loop passes = worst lateness a frame change can have.
    // Expect 2-3 ms; tens of ms means something is starving core 1.
    if (dt > maxLate) maxLate = dt;
    uint16_t before = pl.globalFrame();
    if (pattern == PAT_NONE && pl.update(dt)) dirty = true;
    if (pl.globalFrame() != before || dirty) {
      int64_t a = esp_timer_get_time();
      if (pattern != PAT_NONE) drawPattern(pattern);
      else drawSceneFrame(pl, corner, ctime);
      drawUs = (uint32_t)(esp_timer_get_time() - a);
      frames++;
      dirty = false;
    }

    portENTER_CRITICAL(&snapMux);
    snap.scene = pl.scene();
    snap.frame = pl.frame();
    snap.frameCount = SCENE_INFO[pl.scene()].frameCount;
    snap.holdMs = SCENE_FRAMES[pl.globalFrame()].holdMs;
    snap.elapsedMs = pl.sceneElapsedMs();
    snap.playing = pl.playing();
    snap.loop = pl.loop();
    snap.cycle = pl.cycle();
    snap.corner = corner;
    snap.speed = pl.speedPct();
    snap.brightness = bright;
    snap.pattern = pattern;
    memcpy(snap.ctime, ctime, 6);
    snap.drawUs = drawUs;
    snap.maxLateMs = maxLate;
    snap.framesDrawn = frames;
    portEXIT_CRITICAL(&snapMux);

    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

// ------------------------------------------------------------------ web
static WebServer server(80);

static void send(CmdType t, int32_t v = 0, const char *text = nullptr) {
  Cmd c{t, v, {0}};
  if (text) strlcpy(c.text, text, sizeof c.text);
  xQueueSend(cmdQueue, &c, pdMS_TO_TICKS(20));
}

static void handleState() {
  Snapshot s;
  portENTER_CRITICAL(&snapMux);
  s = snap;
  portEXIT_CRITICAL(&snapMux);
  char buf[512];
  snprintf(buf, sizeof buf,
           "{\"scene\":%u,\"frame\":%u,\"frames\":%u,\"hold\":%u,\"elapsed\":%lu,\"total\":%lu,"
           "\"playing\":%s,\"loop\":%s,\"cycle\":%s,\"corner\":%s,\"speed\":%u,\"bright\":%u,"
           "\"brightMax\":%u,\"pattern\":\"%s\",\"ctime\":\"%s\",\"drawUs\":%lu,\"maxLate\":%lu,"
           "\"drawn\":%lu,\"rssi\":%d,\"heap\":%lu,\"psram\":%lu,\"uptime\":%lu,\"ver\":\"%s\"}",
           s.scene, s.frame, s.frameCount, s.holdMs, (unsigned long)s.elapsedMs,
           (unsigned long)SCENE_INFO[s.scene].totalMs, s.playing ? "true" : "false",
           s.loop ? "true" : "false", s.cycle ? "true" : "false", s.corner ? "true" : "false",
           s.speed, s.brightness, BRIGHTNESS_MAX, PATTERN_NAMES[s.pattern], s.ctime,
           (unsigned long)s.drawUs, (unsigned long)s.maxLateMs, (unsigned long)s.framesDrawn,
           WiFi.getMode() == WIFI_AP ? 0 : WiFi.RSSI(), (unsigned long)ESP.getFreeHeap(),
           (unsigned long)ESP.getFreePsram(), (unsigned long)(millis() / 1000), FW_VERSION);
  server.send(200, "application/json", buf);
}

static void handleScenes() {
  String j = "[";
  for (int i = 0; i < SCENE_COUNT; i++) {
    if (i) j += ',';
    j += "{\"key\":\"";
    j += SCENE_INFO[i].key;
    j += "\",\"title\":\"";
    j += SCENE_INFO[i].title;
    j += "\",\"ms\":";
    j += SCENE_INFO[i].totalMs;
    j += ",\"corner\":";
    j += SCENE_INFO[i].corner ? "true" : "false";
    j += ",\"kind\":\"";
    j += scene::kindName(SCENE_INFO[i].kind);
    j += "\"}";
  }
  j += ']';
  server.send(200, "application/json", j);
}

static bool validTime(const String &t) {
  // HH:MM or H:MM, digits the 3x5 font has, max 5 chars so it fits the corner
  if (t.length() < 4 || t.length() > 5) return false;
  int colon = t.indexOf(':');
  if (colon != (int)t.length() - 3) return false;
  for (size_t i = 0; i < t.length(); i++)
    if ((int)i != colon && !isDigit(t[i])) return false;
  return true;
}

static void handleCmd() {
  String c = server.arg("c");
  long v = server.arg("v").toInt();
  if (c == "select" && v >= 0 && v < SCENE_COUNT) send(CMD_SELECT, v);
  else if (c == "play") send(CMD_PLAY);
  else if (c == "pause") send(CMD_PAUSE);
  else if (c == "toggle") send(CMD_TOGGLE);
  else if (c == "step") send(CMD_STEP, v >= 0 ? 1 : -1);
  else if (c == "restart") send(CMD_RESTART);
  else if (c == "loop") send(CMD_LOOP, v != 0);
  else if (c == "cycle") send(CMD_CYCLE, v != 0);
  else if (c == "speed") send(CMD_SPEED, constrain(v, 10, 400));
  else if (c == "bright") send(CMD_BRIGHT, constrain(v, 0, BRIGHTNESS_MAX));
  else if (c == "corner") send(CMD_CORNER, v != 0);
  else if (c == "ctime" && validTime(server.arg("v"))) send(CMD_CTIME, 0, server.arg("v").c_str());
  else if (c == "pattern") {
    int p = 0;
    for (int i = 0; i < PAT_COUNT; i++)
      if (server.arg("v") == PATTERN_NAMES[i]) p = i;
    send(CMD_PATTERN, p);
  } else {
    server.send(400, "text/plain", "bad command");
    return;
  }
  server.send(200, "text/plain", "ok");
}

static void webTask(void *) {
  server.on("/", [] { server.send_P(200, "text/html", INDEX_HTML); });
  server.on("/api/state", handleState);
  server.on("/api/scenes", handleScenes);
  server.on("/api/cmd", handleCmd);
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  server.begin();
  for (;;) {
    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

static void startNetwork() {
  bool joined = false;
  if (strlen(WIFI_SSID) > 0) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);  // modem sleep adds 100+ ms latency to the page
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(100);
    joined = WiFi.status() == WL_CONNECTED;
  }
  if (joined) {
    snprintf(netLine, sizeof netLine, "%s", WiFi.localIP().toString().c_str());
    Serial.printf("Station: http://%s  (http://%s.local)\n", netLine, MDNS_NAME);
  } else {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_SSID, AP_PASSWORD);
    snprintf(netLine, sizeof netLine, "%s", WiFi.softAPIP().toString().c_str());
    Serial.printf("AP %s: http://%s\n", AP_SSID, netLine);
    if (strcmp(AP_PASSWORD, "CHANGE-ME-PLEASE") == 0)
      Serial.println("WARNING: AP is using the example password from secrets.example.h");
  }
  if (MDNS.begin(MDNS_NAME)) MDNS.addService("http", "tcp", 80);
  netReady = true;
}

// ------------------------------------------------------------------ setup
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf("\nMs. Pac-Man screen test v%s: %d scenes, %d frames, %d colours\n", FW_VERSION,
                SCENE_COUNT, SCENE_FRAME_COUNT, SCENE_PALETTE_SIZE);
  Serial.printf("PSRAM %s, %lu bytes free\n", psramFound() ? "found" : "MISSING",
                (unsigned long)ESP.getFreePsram());

  HUB75_I2S_CFG::i2s_pins pins = {PIN_R1, PIN_G1, PIN_B1, PIN_R2, PIN_G2, PIN_B2,
                                  PIN_A,  PIN_B,  PIN_C,  PIN_D,  PIN_E,  PIN_LAT, PIN_OE, PIN_CLK};
  HUB75_I2S_CFG cfg(PANEL_W, PANEL_H, PANEL_CHAIN, pins);
  cfg.driver = PANEL_DRIVER;
  cfg.i2sspeed = PANEL_CLK;
  cfg.clkphase = PANEL_CLKPHASE;
  cfg.latch_blanking = PANEL_LATCH_BLANKING;
  cfg.min_refresh_rate = PANEL_MIN_REFRESH_HZ;
  cfg.double_buff = true;  // draw into the back buffer, flip when complete: no tearing
  panel = new MatrixPanel_I2S_DMA(cfg);
  if (!panel->begin()) {
    Serial.println("HUB75 begin() failed: out of DMA memory or bad pin config");
    for (;;) delay(1000);
  }
  panel->setBrightness8(BRIGHTNESS_DEFAULT);
  panel->clearScreen();

  cmdQueue = xQueueCreate(16, sizeof(Cmd));
  xTaskCreatePinnedToCore(displayTask, "display", 6144, nullptr, 5, nullptr, 1);
  startNetwork();  // blocks up to 15 s; the display task shows the boot card meanwhile
  xTaskCreatePinnedToCore(webTask, "web", 8192, nullptr, 2, nullptr, 0);
}

void loop() { vTaskDelete(nullptr); }
