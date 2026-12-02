// HUB75 and I/O pin map for an ESP32-S3 N16R8 DevKitC-style board.
// Edit here only. Every pin below was picked to stay clear of:
//   GPIO 26-32  quad SPI flash (and PSRAM chip select). Not on most headers, never usable.
//   GPIO 33-37  OCTAL PSRAM data lines on R8 modules. Using them crashes or corrupts PSRAM
//               the first time anything touches it, even though they're broken out.
//   GPIO 19/20  native USB D-/D+ (upload and serial monitor live here).
//   GPIO 0, 3, 45, 46  strapping pins: a panel input or pull-up on them can stop boot
//               or, on GPIO45 (unless eFuse fixes it), select 1.8 V flash and stop a 3.3 V module booting.
//   GPIO 43/44  UART0, left free for a USB-UART adapter if the native port is busy.
//   GPIO 48 (or 38 on some clones) drives the on-board WS2812; it's left alone.
// Any GPIO works for any HUB75 line: the S3's LCD_CAM peripheral routes through
// the GPIO matrix, so pick for wiring convenience, not function.
#pragma once

// Upper half colour data (rows 0-15)
#define PIN_R1 4
#define PIN_G1 5
#define PIN_B1 6
// Lower half colour data (rows 16-31)
#define PIN_R2 7
#define PIN_G2 15
#define PIN_B2 16
// Row address. A 64x32 panel is 1/16 scan: A-D only. E is reserved for a
// 64x64 (1/32) panel later; set to -1 so the library doesn't drive it.
#define PIN_A 17
#define PIN_B 18
#define PIN_C 8
#define PIN_D 9
#define PIN_E -1  // wire to GPIO10 and change this if you move to a 64x64 panel
// Control
#define PIN_LAT 11
#define PIN_OE 12
#define PIN_CLK 13

// Clock-project extras, reserved now so the pin map doesn't change later.
// Not used by the screen test.
#define PIN_BUTTON 14  // to GND, internal pull-up; long press = AP in the clock firmware
#define PIN_LDR 1      // ADC1_CH0. ADC1 only: ADC2 is unusable while Wi-Fi is on
