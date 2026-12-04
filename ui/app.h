// obd2-sensor app layer: turns the ui.c builders into a live, touch-driven UI.
//
//  - swipe left/right between pages (the page follows your finger)
//  - pages redraw twice a second from the latest data snapshot
//  - alerts: red banner + beeps for critical values, amber notices
//  - night mode (auto by clock, or forced on/off), imperial/metric units
//  - vehicle profiles (profiles.c): picked on first boot, suggested from the
//    VIN; they set alert limits, gear calculation, 4LO detection and which
//    pages show
//  - tire sizes: corrects the speed for non-stock tires
//  - settings screen: hold the status bar for 1 s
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

/* Saved settings. Keys: "profile", "tire_orig", "tire_now" (strings);
 * "night", "metric" (ints). */
typedef struct {
    void (*save_str)(const char *key, const char *value);
    void (*save_int)(const char *key, int value);
    void (*set_beeper)(bool on);             /* drive the alert buzzer */
    void (*next_demo_scenario)(void);        /* settings "Demo data" row; NULL if not simulating */
} app_platform_t;

typedef struct {
    const char *profile;      /* saved profile id; NULL/unknown = first boot (vehicle picker) */
    const char *tire_orig;    /* saved sizes; NULL = profile's stock tire */
    const char *tire_now;
    int  night_mode;          /* app_night_mode_t */
    bool metric;
} app_config_t;

void app_init(const app_platform_t *platform, const app_config_t *config);

/* Hand the app the latest data. Call often (every ~100 ms); it redraws at 2 Hz
 * and runs alert/beeper timing from now_ms. The data source supplies the
 * vehicle's own speed (dash_mph) and rpm; the app works out true speed, gear
 * and 4LO from the profile and tire sizes. */
void app_update(const ui_data_t *d, uint32_t now_ms);

/* For tests and diagnostics. */
typedef enum { APP_SCREEN_DASH, APP_SCREEN_SETUP, APP_SCREEN_SETTINGS, APP_SCREEN_TIRES } app_screen_t;
app_screen_t app_screen(void);
ui_page_t    app_current_page(void);
bool         app_night_active(void);
int          app_profile(void);          /* chosen profile index, -1 = none */
int          app_picked_profile(void);   /* highlighted on the setup screen */
const ui_data_t *app_view(void);         /* the snapshot as last drawn (true speed, gear...) */

#ifdef __cplusplus
}
#endif
