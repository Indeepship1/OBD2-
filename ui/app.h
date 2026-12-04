// obd2-sensor app layer: turns the ui.c builders into a live, touch-driven UI.
//
//  - swipe left/right between pages (the page follows your finger)
//  - pages redraw twice a second from the latest data snapshot
//  - alerts: red banner + beeps for critical values, amber notices
//  - night mode (auto by clock, or forced on/off)
//  - first-boot vehicle picker; settings screen (hold the status bar for 1 s)
//
// Plain LVGL, no hardware calls: the board firmware and the desktop test tool
// (tools/mockups/sim_run.c) both drive it through app_platform_t.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { APP_NIGHT_AUTO, APP_NIGHT_ON, APP_NIGHT_OFF, APP_NIGHT_COUNT } app_night_mode_t;

typedef struct {
    void (*save_vehicle)(int make);          /* persist chosen make */
    void (*save_night_mode)(int mode);       /* persist app_night_mode_t */
    void (*set_beeper)(bool on);             /* drive the alert buzzer */
    void (*next_demo_scenario)(void);        /* settings "Demo data" row; NULL if not simulating */
} app_platform_t;

/* saved_make < 0 means no vehicle chosen yet: the vehicle picker is shown first. */
void app_init(const app_platform_t *platform, int saved_make, int night_mode);

/* Hand the app the latest data. Call often (every ~100 ms); it redraws at 2 Hz
 * and runs alert/beeper timing from now_ms. */
void app_update(const ui_data_t *d, uint32_t now_ms);

/* For tests and diagnostics. */
typedef enum { APP_SCREEN_DASH, APP_SCREEN_SETUP, APP_SCREEN_SETTINGS } app_screen_t;
app_screen_t app_screen(void);
ui_page_t    app_current_page(void);
bool         app_night_active(void);

#ifdef __cplusplus
}
#endif
