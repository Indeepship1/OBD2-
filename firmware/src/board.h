// Waveshare ESP32-S3-Touch-LCD-4.3B hardware: RGB LCD, GT911 touch, CH422G
// IO expander (backlight, resets, SD chip select, isolated outputs).
// Pin map from Waveshare's wiki; see docs/hardware.md.
#pragma once

#include <stdint.h>

// Returns false if the IO expander or the panel failed to start.
bool board_init();

// Copy an RGB565 block into the frame buffer (inclusive coordinates).
void board_lcd_draw(int x1, int y1, int x2, int y2, const void *pixels);

// Latest touch point. Returns true while a finger is down.
bool board_touch_read(int16_t *x, int16_t *y);

// True if the GT911 answered at boot.
bool board_touch_ok();

void board_backlight(bool on);

// Alert beeper on isolated output DO0.
void board_beeper(bool on);
