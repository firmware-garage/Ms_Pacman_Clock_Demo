// Panel tuning. These are the knobs for the problems that show up on real
// panels; the README says what each symptom looks like.
#pragma once

#define PANEL_W 64
#define PANEL_H 32
#define PANEL_CHAIN 1

// Driver chip. Most cheap 64x32 panels use plain shift registers (ICN2037,
// FM6124, MBI5024 behave the same): SHIFTREG. FM6126A and ICN2038S need an
// init sequence at power-up or they stay black / show only a few rows; read
// the chip markings on the back of the panel and change this if so.
// Options: SHIFTREG, FM6124, FM6126A, ICN2038S, MBI5124, SM5266P, DP3246_SM5368
#define PANEL_DRIVER HUB75_I2S_CFG::SHIFTREG

// Output clock. 10 MHz is a safe start with a 20 cm ribbon. Raise to 15/20 MHz
// for a higher refresh rate only if the image stays clean; drop to 8 MHz for
// sparkles, wrong colours on the right side or a smeared image (long or
// unshielded leads, 3.3 V logic straight into a 5 V panel).
#define PANEL_CLK HUB75_I2S_CFG::HZ_10M

// Clock edge. Some panels latch on the other edge: if every pixel is shifted
// one column or the image is garbage, flip this.
#define PANEL_CLKPHASE false

// Blanking (in clock cycles) around the latch while the row address changes.
// Ghosting (a faint copy of a sprite one row above or below) means the row
// switches while OE is still on: raise to 2-4. Costs a little brightness.
#define PANEL_LATCH_BLANKING 2

// The library lowers colour depth until it reaches at least this refresh rate.
// 120 Hz keeps the panel steady on a phone camera; lower values give smoother
// colour gradients but roll on video.
#define PANEL_MIN_REFRESH_HZ 120

// Brightness: 0-255 into setBrightness8(). It scales on-time, so current scales
// roughly linearly with it. BRIGHTNESS_MAX caps what the web page can set, so a
// small bench supply can't be overloaded by a slider.
#define BRIGHTNESS_DEFAULT 64
#define BRIGHTNESS_MAX 255
