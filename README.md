# Ms. Pac-Man clock screen test

Firmware for an ESP32-S3 N16R8 driving one 64x32 HUB75 panel. It plays the 14 approved gag cutscenes at their real frame timing, with the corner clock drawn live on top, plus three clock screens: the 7:45 boot sequence, the 4:00 level 256 kill screen finale and a static font check, so you can judge readability, colour, speed and brightness on the real panel before anything goes into the clock firmware (the "screen test first" item in the requirements note). A web page picks scenes and controls playback.

Status (v1.1.0, December 1, 2026): builds for the S3 and passes 3,439 host checks. It has **not run on hardware yet**; see "What the bench still has to prove".

## Contents

- `tools/gen_scenes.py`: the source of truth for the animations. Sprites, palette and key-frame layouts are copied from `pacman_clock_mockup/gags.py` (the approved mockups); this script animates them on a 50 ms tick and writes `src/scenes_data.h`, `test/host/expected.h` and `previews/`. Rerun it after any artwork change: `python3 tools/gen_scenes.py` (needs Pillow).
- `previews/`: one animated GIF per animated scene (1-16), `17_font_sheet.png` with the four font pages stacked, and `contact.png`. Compare these with the panel; they're what the panel should show, minus LED glare.
- `src/scene_codec.h`, `src/player.*`: frame decode, text overlay and the playback state machine. No Arduino calls, so the host tests run the exact code the S3 runs.
- `src/main.cpp`: panel setup, display task, Wi-Fi and web server. `src/web_ui.h`: the page.
- `include/pins.h`: the pin map. `include/panel_config.h`: driver chip, clock, blanking, refresh and brightness knobs.
- `test/host/`: `make` builds and runs the tests.

## The 17 scenes

The 14 gags run 7.5 to 8.0 s (the note says full-screen scenes last 8 s at most; the test enforces 5 to 8 s). The note gives the boot sequence about 10 s and the finale about 12 s, so those two are longer on purpose; the test enforces 9-11 s and 11-13 s for them. Frames are stored only when the picture changes, so a hold can be 50 ms or several seconds.

| # | Scene | Length | Stored frames |
|---|---|---|---|
| 1 | They Meet: two bows | 7.50 s | 60 |
| 2 | They Meet: cherry meets pretzel | 8.00 s | 86 |
| 3 | They Meet: ghost wedding | 8.00 s | 131 |
| 4 | Junior: drone delivery (no corner clock) | 8.00 s | 100 |
| 5 | Junior: triplets | 8.00 s | 126 |
| 6 | Junior: backordered | 7.75 s | 96 |
| 7 | Junior: gender reveal | 8.00 s | 154 |
| 8 | Family: Pac-van | 7.50 s | 129 |
| 9 | Family: student driver | 8.00 s | 80 |
| 10 | Family: first power pellet | 8.00 s | 88 |
| 11 | Family: empty nest | 8.00 s | 89 |
| 12 | Shop: no start, no click | 8.00 s | 93 |
| 13 | Shop: Monday | 8.00 s | 62 |
| 14 | Shop: Friday | 8.00 s | 145 |
| 15 | Clock: 7:45 boot sequence (no corner clock) | 10.00 s | 86 |
| 16 | Clock: 4:00 level 256 kill screen (no corner clock) | 12.00 s | 95 |
| 17 | Clock: font check, 4 static pages (no corner clock) | 8.00 s | 4 |

1,624 stored frames, 22 colours (the clock screens added none), 543,278 bytes of RLE (3.3 MB raw). Scenes 1-14 are pixel-for-pixel unchanged from v1.0.0: their 1,439 frame CRCs match the old table. The data sits in flash as a const array; decode is a few microseconds per frame, so PSRAM isn't needed for playback here. The clock firmware can still pre-render into PSRAM as the note plans.

### Assumptions I made about motion (the mockups give one key frame each)

The mockups fix the layout and the payoff. Everything about how each scene gets there is my choice, and every one is a single edit in `gen_scenes.py`:

- Timing base is 50 ms (20 fps). Pac-Man and Ms. Pac-Man chomp every 150 ms while moving and stop with mouths open when still; ghost skirts flicker every 200-300 ms.
- **Two bows:** the pair walk in, the heart pops (small, then full), then both bows lift off, fly to the middle and become the big bow. The heart pulses dim/bright at the end.
- **Cherry meets pretzel:** both walk in holding their snack, the snacks pop straight up off screen, then they eat the dot row from both ends toward the middle; the heart rises once the row is gone.
- **Ghost wedding:** Inky's book flaps open and shut. Pinky's eyes close and tears run down both sides; the dot row bobs and floats upward.
- **Drone:** propellers alternate pose every 100 ms; the drone wobbles in, Junior hangs on a grey tether, gets dropped on Blinky's head, the drone flies off the top. The camera flash is **two full-white frames (100 ms)**: that's the highest current in the whole test, see power.
- **Triplets:** three stork trips 2.25 s apart; the third stork bobs and sweats. The parents flip upside down at 7.0 s.
- **Backordered:** the stork stops facing the parents while "BACKORDERED" slides in and stops centred, then he turns and leaves.
- **Gender reveal:** propeller cap cycles three poses every 50 ms; confetti bursts at 2.5 s and the ghosts turn pink/blue one at a time 200 ms apart.
- **Pac-van:** the van crosses left to right with the ghosts fleeing ahead; wheels and Juniors bounce, exhaust puffs. The frightened ghosts flash white for the last 3 s like the arcade end-of-fright warning.
- **Student driver:** jerky student pacing (lurch, lurch, stop); each cone tips over when the car reaches it.
- **First power pellet:** Junior eats it, all ghosts go frightened blue, Mom comes over, and the pellet is "taken away" (slides back beside her). "GROUNDED" blinks, then holds.
- **Empty nest:** both parents wave; "BYE JR" appears at 1.5 s; the car leaves the panel at 6.25 s.
- **No start, no click:** Inky slides in and probes Ms. Pac-Man (marching dots on the lead), then the lead goes up and over to the + post where her bow is; the bow flashes white once found.
- **Monday:** the ghosts drift right at 2.4 px/s with half-lidded eyes, blinking at staggered times, coffee steaming.
- **Friday:** the ghosts bounce to a beat (400 ms), sway, and a glint slides across each pair of shades.
- Text I added to make a scene read on 64x32: STUDENT DRIVER, GROUNDED, BYE JR, NO CLICK, MONDAY, FRIDAY, DELIVERED, BACKORDERED (all from the mockups or the note).
- Corner clock: drawn by the firmware, not baked in, so you can set any time from the page and check a full five-character time like "12:58". It gets a 1-pixel black moat so a passing sprite doesn't merge with the digits. Sprites touch that box in scenes 2 (snacks flying up, 21 frames) and 5 (the tired stork's bob, 6 frames); the moat hides them there for a moment. Worth a look on the panel.

## The clock screens (15-17)

The boot sequence and the finale follow the requirements note step for step and the key frames in `Pacman clock boot sequence mockup.png` and `Pacman clock kill screen mockup.png`; the font check follows `Pacman clock font mockup.png`. All sprites, the junk pattern and both fonts are this project's own pixel art from the mockups. Nothing is traced from the arcade game, and the junk is an original layout that only suggests the level-256 screen.

**Per-frame level.** Each stored frame now has a level byte (0-255) that scales its colours on top of the panel brightness. The gags are all 255. The boot uses it for the brightness ramp and the finale for its fades, so a fade costs one stored frame per step, not a recoloured palette. In the clock firmware the photoresistor sets the real day and evening levels; here the ramp and the 28% evening level are baked in so you can judge them at a known panel brightness.

**Corner clock: off on all three.** Each one draws its own big time (the boot drops 7:45 in, the finale shows 3:59 and 4:00, the font pages show the time font), so a second time in the corner would be clutter. The corner checkbox has no effect on them.

### Choices I made (each is an edit in `tools/gen_scenes.py`)

**15. 7:45 boot sequence, 10.0 s** (the note's step times):
- 0.0-0.5 s, power-on garbage: random pixels in the seven sprite colours, about 45% lit, a new pattern every 100 ms (fixed seeds, so it's the same each time).
- 0.5-2.0 s, self-test: "RAM" typed one letter per 50 ms at x=8, " OK" 300 ms later; then "ROM" and " OK" the same way on the second line. White.
- 2.0-3.0 s, crosshatch: white lines every 8 px plus the right and bottom edges, static.
- 3.0-5.4 s, roll call: each ghost slides in from the left edge in 300 ms and its name appears in its colour when it stops; one every 600 ms: BLINKY, PINKY, INKY, SUE.
- 5.4-6.6 s, "STARRING" (white), then "MS PAC-MAN" (yellow) 200 ms later while she walks in from the left, chomping, and stops at x=28.
- 6.6-8.0 s, "READY!": blue border, two dot rows, Ms. Pac-Man still in the middle.
- 8.0-10.0 s: 7:45 drops in from above in 400 ms at 30% level. Then the date (MON NOV 16), the maze line, the dot row and Ms. Pac-Man (walking in to x=6) appear, and the level steps up every 200 ms: 30, 44, 58, 72, 86, 100% (77 to 255), held to the end.
- Sample date MON NOV 16 is baked in, as on the mockup; the clock firmware will draw the real date.

**16. 4:00 level 256 kill screen, 12.0 s:**
- 0-2 s: 3:59 with FRI NOV 13, level counter "255" bottom left (white). Ms. Pac-Man eats the last six dots of the row and stops at x=55; Blinky follows 21 px behind.
- 2.0 s, rollover: the time turns to 4:00, the counter to "256", the sprites clear, and the right half fills with junk one 4-px column every 250 ms, left to right (full at 3.75 s). Ms. Pac-Man reappears at x=12 at 2.3 s and walks to x=21, where she stops at the edge of the junk.
- The junk: one cell per 4x6 block across x=32-63, each a random 3x5 glyph from the clock's own font in a random sprite colour, one in four upside down, three in ten with a stray multicoloured underline. Each cell overwrites what was under it, so the right half of the time and date and the maze line get eaten. Fixed seed 256, so it's identical every day, as the note asks.
- 4.0-5.5 s: the four ghosts arrive at the mockup's spots in the junk, Blinky from below and the other three from the left, 200 ms apart; the counter clears. From 5.5 s they drift one pixel at random every 200 ms.
- 7-10 s: "GAME OVER" (red) on a cleared band, junk above and below, the top dot row. 3 s, as in the note.
- 10.0-10.8 s: fade out in 200 ms steps (75, 50, 25%, black). 10.8-12 s: the evening clock (4:00, FRI NOV 13) fades in, 9, 19, 28%, and holds at 28% (level 71, the mockup's dim value).

**17. Font check, 4 static pages, 2.0 s each:**
- Page 1: the font mockup's reference layout: 10:47, WED NOV 11, maze line, Blinky, Ms. Pac-Man, four dots and a power pellet.
- Page 2: time digits 0-3 and the colon ("01:23" at the real clock position), all ten 3x5 digits, and the punctuation "- . : !".
- Page 3: time digits 4-7 ("45:67") and the full 3x5 alphabet, A-M on row 18 and N-Z on row 25.
- Page 4: time digits 8 and 9, and a 3x5 "8" in each text colour the screens use: white, yellow, corner dim yellow, red, pink, cyan, orange, dot peach. Thin strokes in a colour are where a missing or weak colour line shows first.
- Use pause and the frame stepper to hold a page as long as you like. Loop and cycle-all treat it like any other scene.
- I added Q, X and Z to the 3x5 font so the alphabet is complete (it had every other letter). The gags don't use them, so their frames are unchanged.

## Wiring

### Pin map (edit `include/pins.h`)

| HUB75 | GPIO | | HUB75 | GPIO |
|---|---|---|---|---|
| R1 | 4 | | A | 17 |
| G1 | 5 | | B | 18 |
| B1 | 6 | | C | 8 |
| R2 | 7 | | D | 9 |
| G2 | 15 | | E | not used (-1); GPIO10 reserved |
| B2 | 16 | | LAT | 11 |
| GND | GND (all of them) | | OE | 12 |
| | | | CLK | 13 |

Reserved for the clock: button GPIO14 (to GND, internal pull-up), photoresistor GPIO1 (ADC1_CH0).

Why these pins:

- **GPIO 33-37 are the octal PSRAM bus on an R8 module** (35, 36, 37 are on the header and look free). The requirements note only lists 35-37, but 33 and 34 are PSRAM data too on octal parts. Drive any of them and the first PSRAM access corrupts data or crashes. Nothing here touches 33-37.
- **GPIO 26-32** are the SPI flash; never on the header on most boards.
- **GPIO 19/20** are native USB. Leaving them free keeps upload and the serial monitor on one cable.
- **Strapping pins 0, 3, 45, 46** are avoided. HUB75 inputs are high impedance, but a panel or level shifter can still pull a line at reset. GPIO0 low at boot is download mode; GPIO45 can select 1.8 V flash on parts that don't fix it in eFuse.
- **GPIO 43/44** (UART0) are left for a USB-UART adapter, and **48** (on-board RGB LED on most DevKitC clones; 38 on some) is left alone.
- **ADC1 for the photoresistor:** ADC2 can't be read while Wi-Fi is on.
- On the S3 the library drives HUB75 through the LCD_CAM peripheral and GDMA, and every signal goes through the GPIO matrix, so any free GPIO works for any line. Choose for short, tidy wiring, not function.

### Logic level

The panel's inputs are 5 V CMOS (74HC245 or similar buffers, or the driver chips directly). 3.3 V high is usually read as high, and most people run these panels straight from an ESP32. If you see sparkles, colour noise on the right side, or rows that jump, before blaming code: shorten the ribbon, add a ground wire alongside it, drop `PANEL_CLK` to 8 MHz, and if it's still bad add a 74AHCT245 (or HCT245) powered from 5 V as a level shifter. Don't use the bidirectional MOSFET modules from the cluster trainer here: their pull-ups and the MOSFET's slow rising edge can't keep up with a 10 MHz clock.

### Power (separate 5 V supply)

- **Never power the panel from the S3's 5 V pin or USB.** Feed the panel's own power connector from a 5 V supply. Tie supply ground, panel ground and S3 ground together. The S3 can take 5 V from the same supply into its 5V pin, or stay on USB while you test (grounds still common).
- **Current:** a 64x32 panel's worst case (all white, full brightness) is commonly quoted at 2 to 4 A depending on pitch and LEDs (measure yours); use a 5 V 4 A supply as the bench minimum. This test's normal scenes light well under 15% of the pixels, so typical draw is a few hundred mA. The drone's camera flash and the "white" test pattern are the worst case: measure them with your meter in series at full brightness and you have the real number for the clock's supply.
- **Brightness vs current:** brightness here scales OE on-time, so current tracks it nearly linearly. `BRIGHTNESS_MAX` in `panel_config.h` caps the slider if a small supply browns out (symptom: the S3 resets or the panel flickers on the flash frame).
- Put a 1000 µF electrolytic across the panel's power input. Each row switch pulls a current step, and a long thin lead gives you ripple you'll see as faint banding.
- Use the panel's power lead (thick wires, spade or screw lugs), not the ribbon, for 5 V.

## Flashing

1. Copy `include/secrets.example.h` to `include/secrets.h`. Set `WIFI_SSID`/`WIFI_PASSWORD` for home, or leave the SSID empty for AP only (needed on school Wi-Fi, which blocks device-to-device traffic). Change `AP_PASSWORD`. Without `secrets.h` it still builds, with a compiler warning, AP only and the example password, and it prints a warning on the serial port.
2. `pio run -t upload` (native USB port). If upload won't start, hold BOOT, tap RESET, release BOOT.
3. `pio device monitor`: you should see the scene count and "PSRAM found". "PSRAM MISSING" means the board isn't really an R8 or the board config is wrong.
4. The panel shows "MS PAC TEST V1.0.0", then "IP" or "AP" with the address for 4 s, then scene 1 starts looping.
5. Open the address (station mode also answers at `http://mspac.local`). AP mode: join `MSPAC-TEST`, open `http://192.168.4.1`.

After an artwork change: `python3 tools/gen_scenes.py`, `make -C test/host`, then upload.

## The web page

Scene buttons (1-17, with length; drone is marked full screen, and 15-17 sit under a "Clock screens" heading marked 7:45 boot, 4:00 finale and static pages), Play/Pause, step one stored frame back or forward (pauses; on the font check that's one page), Restart, Loop scene, Cycle all 17 (plays through 1 to 17 and wraps), corner clock on/off and its text, brightness slider (0-255), speed 25/50/100/200% (slow motion for checking details like Pinky's tears and the propeller cap), and panel test patterns. Status shows frame number, hold time, scene position, draw time, the worst display-loop gap, Wi-Fi signal, heap and PSRAM. With Loop off and Cycle off a scene stops on its last frame.

Test patterns: red, green, blue, white (one colour channel at a time finds a dead R/G/B line; white is the current test), grid (border and every 8th line: catches wrong scan type, swapped halves and missing rows), rows (lights rows 0, 1, 2, 4, 8 in red and 16, 17, 18, 20, 24 in green: a missing or swapped address line A/B/C/D shows up as the wrong row), palette (every colour the scenes use, as swatches).

## How the display stays clean while Wi-Fi works

- **Refresh is hardware.** LCD_CAM plus GDMA clock the bit-planes out continuously from DMA memory; the CPU isn't involved per row, so Wi-Fi interrupts or a slow web client can't stall the scan. That's what kills flicker.
- **Double buffering stops tearing.** The display task draws the whole next frame into the back buffer, then `flipDMABuffer()`. In library 3.1.1 the flip is armed at the end of the frame being shown and waits for it, so the panel never shows half of one frame and half of the next. Every pixel, black included, is redrawn each time, because the back buffer still holds the frame from two flips ago.
- **One task owns the panel.** `displayTask` runs on core 1 at priority 5. Wi-Fi runs on core 0 and so does `webTask`. The web handlers only post to a queue and copy a snapshot; they never draw.
- **Timing locked to the clock.** The player accumulates real elapsed time in ms x 100, so frame changes land on the exact cumulative hold time with no drift, at any speed. A stall catches up instead of slowing the scene. The tests check every frame change in all 17 scenes at 25, 50, 100, 200 and 400%.
- `WiFi.setSleep(false)` keeps the page responsive (modem sleep adds 100+ ms per request). It costs some mA, irrelevant next to the panel.

## Panel pitfalls and the knobs for them

- **Scan type.** A 64x32 panel is normally 1/16 scan: A-D address lines, rows 0-15 and 16-31 lit in pairs. Some outdoor panels are 1/8 scan with a scrambled pixel order: the grid pattern comes out as broken blocks. The library has virtual-display remapping for those; the README isn't going to guess yours before it arrives.
- **Driver chip.** Read the chips on the back. ICN2037, FM6124, MBI5024 and most generic ones are plain shift registers (`SHIFTREG`). **FM6126A** and **ICN2038S** need an init sequence at power-up or they stay black or show only a few lit rows: set `PANEL_DRIVER` to match. Panels with SM16380 or other PWM-in-chip drivers need a different library altogether.
- **Ghosting** (a faint copy of a sprite one row above or below, worst on bright yellow on black): the row address changes while the LEDs are still on. Raise `PANEL_LATCH_BLANKING` from 2 to 3-4. Costs a little brightness.
- **Clock phase.** If the image is shifted a column or is garbage, flip `PANEL_CLKPHASE`.
- **Clock speed.** 10 MHz is the safe start. Faster gives more colour depth at the same refresh; slower fixes signal-integrity noise.
- **Refresh vs colour depth.** `PANEL_MIN_REFRESH_HZ` 120 keeps it steady on a phone camera (useful for recruitment videos). The library trades colour depth to meet it; at 64x32 it should keep full depth anyway.
- **Dim colours.** Low brightness crushes dark colours first: the dim heart (120,20,45) and the grey steam may vanish at night brightness. That's exactly what this test is for; check the palette pattern at your night setting.
- **Gamma.** Colours are sent as-is from the mockup palette (no gamma table). LED panels look washed out and greens run hot compared with the screen previews; if so, correct the palette in `gen_scenes.py` rather than adding a runtime curve.

## Build and test results

- `pio run` (pioarduino stable, Arduino core 3.x, library ESP32 HUB75 LED MATRIX PANEL DMA Display 3.1.1): **success**. v1.1.0: flash 24.0% (1,571,119 of 6,553,600 bytes, the app slot of `default_16MB.csv`; v1.0.0 was 21.5%). RAM 15.8% (51,724 of 327,680 bytes) static, unchanged; the two panel DMA buffers are allocated at `begin()` and don't show in that figure.
- Warnings: two unused variables inside the library's `gdma_lcd_parallel16.cpp`, and the `secrets.h not found` reminder (gone once you create it). None from this project's code.
- Host tests (`make -C test/host`): **3,439 passed, 0 failed**, no compiler warnings. They check: 17 scenes (14 gags then boot, finale, font), contiguous frame tables, unique JSON-safe keys and titles; every hold a multiple of 50 ms and summing to the scene length; gags 5-8 s, boot 9-11 s, finale 11-13 s, font check at most 8 s; every one of the 1,624 frames decodes to exactly 64x32 (2,048 pixels) with no overrun and matches the generator's pixels by CRC32; every gag frame at full level; no corner clock on the clock screens; the boot ramp starts near 30%, only rises and ends at 100%; the finale ends held at level 71; each font page holds at least 2 s at full level; the 3x5 font has A-Z, 0-9 and the punctuation; level rounding; the palette fits the 32-swatch pattern; malformed RLE is refused; the corner clock fits and stays in its box; text clips at the panel edge; frame-change timing at five speeds for all 17 scenes; loop, cycle 14 to 15 to 16 to 17 and 17 back to 1, cycle through all 17, step wrap both ways, pause, stall catch-up, speed change mid-frame, clamping.
- Build warnings in v1.1.0: only the reminder that `include/secrets.h` is missing. The library was already compiled from the v1.0.0 build, so its two unused-variable warnings didn't print this time; they're inside the library and harmless.

## What the bench still has to prove

1. **Panel lights at all with this driver setting.** Grid pattern first. Black or a few rows: the driver chip (FM6126A/ICN2038S). Broken blocks: scan type.
2. **Address and colour lines.** Rows pattern and each colour; any wrong row or missing colour is a wiring fault on that pin.
3. **Ghosting and noise** at 10 MHz with your ribbon; tune blanking and clock.
4. **Current.** Meter in series: idle scene, white pattern and drone flash at brightness 64, 128 and 255. Sets the clock's supply and `BRIGHTNESS_MAX`.
5. **No glitch under Wi-Fi load.** Hammer the page (several phones, rapid scene changes) while watching the panel; the status line's worst loop gap should stay a few ms (it turns red above 20 ms).
6. **Readability per scene** at day and night brightness: Pinky's tears, the propeller cap, the confetti, 3x5 text, the dim heart pulse, the corner clock moat in scenes 2 and 5.
7. **Speed feel.** If a scene feels rushed or slow at 100%, note which and by how much; the generator changes it.
8. **PSRAM found** on the serial monitor, confirming the N16R8 board config.
9. **Boot sequence (15):** the garbage frames are the busiest image in the test after white; check current there too. The 30% start of the ramp and each 14% step should be visible as steps but not as flicker; the six-pixel "RAM OK" text and the ghost names should read from across the shop.
10. **Kill screen (16):** whether the junk reads as glitch rather than noise, whether the 28% evening clock is readable at your evening brightness (it's 28% of whatever the slider is set to, so at slider 64 it's very dim), and whether the 200 ms fade steps look smooth enough or want more steps.
11. **Font check (17):** every glyph in each colour, the colon dots, the 1-px gaps in the 3x5 font at night brightness, and whether the corner dim yellow and dot peach are distinct from yellow and white on your panel.

Once these pass, the scene data and player move into the clock firmware as they are; only the trigger (time slots) and the real time for the corner clock change.
