// obd2-sensor user interface (LVGL 9).
//
// Plain LVGL with no hardware calls, so the same code runs on the
// ESP32-S3 board and in the desktop mockup/simulator tool (tools/mockups).
// Step 2 builds static pages from a sample data snapshot. Step 3 adds live
// updates, swipe navigation and input handling on top of these builders.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_W 800
#define UI_H 480
#define UI_STATUS_H 52   /* status bar height; pages fill the rest */

typedef enum {
    UI_PAGE_VITALS,
    UI_PAGE_TOW,
    UI_PAGE_TRAIL,
    UI_PAGE_TRACK,
    UI_PAGE_DIESEL,
    UI_PAGE_DIAG,
    UI_PAGE_COUNT
} ui_page_t;

typedef enum { UI_LEVEL_OK, UI_LEVEL_WARN, UI_LEVEL_CRIT } ui_level_t;

/* One snapshot of everything the screens can show. Units are the display
 * units (°F, mph, psi, ft). NAN means "not reported by this vehicle". */
typedef struct {
    const char *vehicle_name;     /* "2020 Toyota Tacoma" */
    const char *clock;            /* "4:12" */
    bool night;
    bool obd_link;
    int  gps_sats;
    int  days_since_sync;
    bool low_range;               /* 4LO detected from gear ratio */
    bool diesel;

    float atf_pan_f, atf_conv_f, coolant_f, iat_f;
    float battery_v, load_pct, throttle_pct;
    int   gear;                   /* 0 = unknown / converter slipping */
    float true_mph, dash_mph;     /* corrected for tire size vs. what the cluster shows */

    float elevation_ft;
    float heading_deg;

    /* track page */
    float trip_mi;
    const char *moving_time;
    float max_elev_ft;
    const lv_point_precise_t *route; int route_len;

    /* diesel */
    float egt_f, boost_psi, rail_kpsi, dpf_soot_pct, def_pct;
    bool  regen_active;

    /* diagnostics */
    int dtc_count;
    const char *dtc_code, *dtc_desc, *dtc_note;
    float stft_b1, ltft_b1, stft_b2, ltft_b2;
    const char *vin_masked, *protocol;
    int supported_pids;
} ui_data_t;

/* Alert thresholds come from the vehicle profile in later steps. */
ui_level_t ui_level_atf(float f);
ui_level_t ui_level_coolant(float f);
ui_level_t ui_level_battery(float v);

void      ui_theme_set_night(bool night);

/* Builders. Each returns the created object; coordinates are relative to parent. */
lv_obj_t *ui_status_bar(lv_obj_t *parent, const char *title, int page_idx, int page_count,
                        const ui_data_t *d);
lv_obj_t *ui_page(lv_obj_t *parent, ui_page_t page, const ui_data_t *d);
lv_obj_t *ui_vehicle_setup(lv_obj_t *parent, const ui_data_t *d);
lv_obj_t *ui_settings(lv_obj_t *parent, const ui_data_t *d);
lv_obj_t *ui_banner(lv_obj_t *parent, const char *text, ui_level_t level);

const char *ui_page_title(ui_page_t page);

#ifdef __cplusplus
}
#endif
