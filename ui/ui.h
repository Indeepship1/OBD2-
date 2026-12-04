// obd2-sensor user interface (LVGL 9).
//
// Plain LVGL with no hardware calls, so the same code runs on the
// ESP32-S3 board and in the desktop mockup/simulator tool (tools/mockups).
// The builders here draw one screen from a data snapshot. app.c (step 3) keeps
// them live: swipe navigation, periodic redraws, alerts and touch actions.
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

    /* 10-minute trends for the Tow page (oldest first). NULL = sample curves. */
    const int16_t *hist_atf, *hist_conv, *hist_cool;
    int hist_len;

    /* clock as 0-23 hour, for automatic night mode */
    int hour24;

    /* raw inputs used by app.c (step 4) */
    float rpm;                    /* engine rpm; NAN = unknown */
    const char *vin;              /* full VIN from the ECU, NULL = not read yet (never shown) */

    /* display units: values above are always imperial; builders convert */
    bool metric;

    /* vehicle setup screen (filled by app.c from the profiles) */
    const char *setup_caption;    /* "DETECTED FROM VIN" */
    const char *setup_name;       /* "Toyota Tacoma" */
    const char *setup_sub;        /* "2020 · 3.5L V6 · 6-speed automatic · 4x4" */
    const char *setup_note;       /* "Trans temp: community data, not yet verified" */
    const char *const *chips; int n_chips, chip_sel;
    const char *chips_caption;    /* NULL = "OR CHOOSE A DIFFERENT VEHICLE" */
    bool chips_back;              /* show an "ALL MAKES" link (sends UI_ACT_PICK_CHIP, arg 255) */
    bool setup_first_boot;        /* no vehicle chosen yet: no back arrow */

    /* tires: setup tile, tire screen, settings row */
    const char *tire_orig, *tire_now;   /* "265/70R16", "285/70R17" */
    float tire_orig_in, tire_now_in;    /* diameters */

    /* settings values */
    const char *night_mode_text;  /* e.g. "Auto, 7 PM-7 AM"; NULL = default */
    const char *demo_text;        /* simulated-data scenario; NULL hides the row */
} ui_data_t;

/* Alert limits (°F) for the current vehicle. 0 disables a limit. */
typedef struct {
    float atf_warn, atf_crit, conv_warn, conv_crit, cool_warn, cool_crit, egt_warn, egt_crit;
} ui_limits_t;
void ui_set_limits(const ui_limits_t *l);
ui_level_t ui_level_conv(float f);
ui_level_t ui_level_egt(float f);

/* Unit helpers shared with app.c (banner text). */
float       ui_temp(float f, bool metric);        /* °F -> display */
const char *ui_temp_unit(bool metric);            /* "°F" / "°C" */

/* Touch actions reported by the builders. app.c handles them. */
typedef enum {
    UI_ACT_USE_VEHICLE,      /* vehicle setup: USE THIS */
    UI_ACT_PICK_CHIP,        /* arg = chip index on the setup screen */
    UI_ACT_EDIT_TIRE,        /* opens the tire screen */
    UI_ACT_TIRE_STEP,        /* arg: 0 original smaller, 1 original bigger, 2 now smaller, 3 now bigger */
    UI_ACT_SETTINGS_ROW,     /* arg = row (ui_settings_row_t) */
    UI_ACT_BACK,             /* back arrow on setup/settings */
    UI_ACT_BANNER_CLOSE,     /* tap on a notice banner */
    UI_ACT_BANNER_SNOOZE,    /* swipe down / hold on a critical banner */
} ui_action_t;

typedef enum {
    UI_ROW_VEHICLE, UI_ROW_TIRES, UI_ROW_UNITS, UI_ROW_STAY_AWAKE, UI_ROW_LOW_BATT,
    UI_ROW_NIGHT, UI_ROW_WIFI, UI_ROW_STORAGE, UI_ROW_DEMO, UI_ROW_COUNT
} ui_settings_row_t;

typedef void (*ui_action_cb_t)(ui_action_t action, int arg);
void ui_set_action_cb(ui_action_cb_t cb);


/* Alert thresholds come from the vehicle profile in later steps. */
ui_level_t ui_level_atf(float f);
ui_level_t ui_level_coolant(float f);
ui_level_t ui_level_battery(float v);

void      ui_theme_set_night(bool night);

/* Builders. Each returns the created object; coordinates are relative to parent. */
/* page_idx < 0 marks a sub-screen (setup/settings); back_arrow adds a "<" before the title. */
lv_obj_t *ui_status_bar(lv_obj_t *parent, const char *title, int page_idx, int page_count,
                        const ui_data_t *d);
lv_obj_t *ui_status_bar_ex(lv_obj_t *parent, const char *title, int page_idx, int page_count,
                           const ui_data_t *d, bool back_arrow);
lv_obj_t *ui_page(lv_obj_t *parent, ui_page_t page, const ui_data_t *d);
lv_obj_t *ui_vehicle_setup(lv_obj_t *parent, const ui_data_t *d);
lv_obj_t *ui_settings(lv_obj_t *parent, const ui_data_t *d);
lv_obj_t *ui_tires(lv_obj_t *parent, const ui_data_t *d);
lv_obj_t *ui_banner(lv_obj_t *parent, const char *text, ui_level_t level);
void      ui_banner_set_text(lv_obj_t *banner, const char *text);

/* Clears LV_OBJ_FLAG_CLICKABLE on obj and all descendants, so presses fall
 * through to whatever is underneath (used for the live status bar). */
void      ui_make_unclickable(lv_obj_t *obj);

const char *ui_page_title(ui_page_t page);

#ifdef __cplusplus
}
#endif
