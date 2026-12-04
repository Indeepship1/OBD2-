// obd2-sensor app layer. See app.h.
#include "app.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define REDRAW_MS        500        /* live page redraw rate */
#define HIST_N           20         /* trend points ... */
#define HIST_PERIOD_MS   30000      /* ... every 30 s = 10 minutes */
#define SETTINGS_HOLD_MS 1000       /* hold the status bar this long to open settings */
#define SNOOZE_MS        (5 * 60 * 1000)
#define NOTICE_HIDE_MS   (24u * 60 * 60 * 1000)
#define TOAST_MS         2500
#define BEEP_REPEAT_MS   60000      /* repeat the beeps while a critical alert stays up */
#define SYNC_NOTICE_DAYS 17.5f      /* 2.5 weeks */

static struct {
    app_platform_t pf;
    int  make;                      /* chosen make, -1 = none yet */
    int  pick_make;                 /* highlighted on the setup screen */
    int  night_mode;
    app_screen_t screen;

    ui_data_t d;                    /* latest snapshot (strings owned by caller) */
    uint32_t now;
    bool have_data;

    /* built objects */
    lv_obj_t *scr, *sb_holder, *tv;
    lv_obj_t *tiles[UI_PAGE_COUNT];
    ui_page_t tile_page[UI_PAGE_COUNT];
    int n_tiles, cur_tile;
    ui_page_t want_page;            /* page to keep across rebuilds */
    bool built, built_night, built_diesel, rebuild_pending, scrolling;
    uint32_t last_redraw;

    /* status-bar hold */
    uint32_t hold_start; bool holding, hold_fired;

    /* trends */
    int16_t h_atf[HIST_N], h_conv[HIST_N], h_cool[HIST_N];
    int hist_len; uint32_t last_hist;

    /* banner (one slot: critical > toast > notice) */
    lv_obj_t *banner; ui_level_t banner_level; char banner_key[16];
    char toast[96]; uint32_t toast_until;
    uint32_t snooze_until, notice_hidden_until;
    bool notice_hidden;
    char crit_key[16];              /* which critical alert is active ("" = none) */

    /* beeper */
    uint32_t beep_start; bool beeping, beeper_on;
} A;

/* ------------------------------------------------------------------ helpers */
static bool night_active(void)
{
    switch (A.night_mode) {
    case APP_NIGHT_ON:  return true;
    case APP_NIGHT_OFF: return false;
    default:            return A.d.hour24 >= 19 || A.d.hour24 < 7;
    }
}

static const char *night_text(void)
{
    static const char *t[] = { "Auto \xC2\xB7 7 PM \xE2\x80\x93 7 AM", "Always on", "Off" };
    return t[A.night_mode % APP_NIGHT_COUNT];
}

static const char *vehicle_text(void)
{
    static char b[64];
    if (A.make < 0) return "Not set";
    if (A.make == 0) return "2020 Toyota Tacoma \xC2\xB7 3.5L V6";
    snprintf(b, sizeof b, "%s \xC2\xB7 generic OBD-II", ui_make_name(A.make));
    return b;
}

/* the snapshot as the builders should see it */
static ui_data_t view(void)
{
    ui_data_t v = A.d;
    v.night = night_active();
    v.vehicle_name = vehicle_text();
    v.night_mode_text = night_text();
    if (!A.pf.next_demo_scenario) v.demo_text = NULL;
    v.setup_make = A.pick_make;
    v.setup_first_boot = A.make < 0;
    if (A.hist_len >= 2) {
        v.hist_atf = A.h_atf; v.hist_conv = A.h_conv; v.hist_cool = A.h_cool;
        v.hist_len = A.hist_len;
    }
    return v;
}

static void toast(const char *msg)
{
    snprintf(A.toast, sizeof A.toast, "%s", msg);
    A.toast_until = A.now + TOAST_MS;
}

/* ------------------------------------------------------------------ trends */
static int16_t clamp16(float f) { return isnan(f) ? 0 : (int16_t)lroundf(f); }

static void hist_push(void)
{
    if (A.hist_len == 0) {   /* first sample: flat line so the chart isn't empty */
        for (int i = 0; i < HIST_N; i++) {
            A.h_atf[i] = clamp16(A.d.atf_pan_f); A.h_conv[i] = clamp16(A.d.atf_conv_f);
            A.h_cool[i] = clamp16(A.d.coolant_f);
        }
        A.hist_len = HIST_N;
        return;
    }
    memmove(A.h_atf, A.h_atf + 1, (HIST_N - 1) * sizeof(int16_t));
    memmove(A.h_conv, A.h_conv + 1, (HIST_N - 1) * sizeof(int16_t));
    memmove(A.h_cool, A.h_cool + 1, (HIST_N - 1) * sizeof(int16_t));
    A.h_atf[HIST_N - 1] = clamp16(A.d.atf_pan_f);
    A.h_conv[HIST_N - 1] = clamp16(A.d.atf_conv_f);
    A.h_cool[HIST_N - 1] = clamp16(A.d.coolant_f);
}

/* ------------------------------------------------------------------ building */
static void draw_status_bar(void)
{
    if (!A.sb_holder) return;
    lv_obj_clean(A.sb_holder);
    ui_data_t v = view();
    lv_obj_t *bar;
    if (A.screen == APP_SCREEN_DASH) {
        ui_page_t p = A.n_tiles ? A.tile_page[A.cur_tile] : UI_PAGE_VITALS;
        bar = ui_status_bar(A.sb_holder, ui_page_title(p), A.cur_tile, A.n_tiles, &v);
        ui_make_unclickable(bar);   /* presses land on the holder (hold for settings) */
    } else {
        bar = ui_status_bar_ex(A.sb_holder,
                               A.screen == APP_SCREEN_SETUP ? "VEHICLE SETUP" : "SETTINGS",
                               -1, 0, &v, !(A.screen == APP_SCREEN_SETUP && A.make < 0));
    }
    (void)bar;
}

static void draw_tile(int i)
{
    if (i < 0 || i >= A.n_tiles) return;
    ui_data_t v = view();
    lv_obj_clean(A.tiles[i]);
    ui_page(A.tiles[i], A.tile_page[i], &v);
}

static void tv_event(lv_event_t *e)
{
    lv_event_code_t c = lv_event_get_code(e);
    if (c == LV_EVENT_SCROLL_BEGIN) A.scrolling = true;
    else if (c == LV_EVENT_SCROLL_END) { A.scrolling = false; A.last_redraw = 0; }
    else if (c == LV_EVENT_VALUE_CHANGED) {
        lv_obj_t *t = lv_tileview_get_tile_active(A.tv);
        for (int i = 0; i < A.n_tiles; i++)
            if (A.tiles[i] == t) { A.cur_tile = i; A.want_page = A.tile_page[i]; }
        draw_status_bar();
    }
}

static void holder_event(lv_event_t *e)
{
    lv_event_code_t c = lv_event_get_code(e);
    if (A.screen != APP_SCREEN_DASH) return;
    if (c == LV_EVENT_PRESSED) { A.holding = true; A.hold_fired = false; A.hold_start = A.now; }
    else if (c == LV_EVENT_RELEASED || c == LV_EVENT_PRESS_LOST) A.holding = false;
}

static void build_all(void)
{
    ui_theme_set_night(night_active());
    A.built_night = night_active();
    A.built_diesel = A.d.diesel;
    A.banner = NULL; A.banner_key[0] = 0;
    A.sb_holder = A.tv = NULL;
    A.n_tiles = 0;

    if (!A.scr) {
        A.scr = lv_screen_active();
        lv_obj_remove_style_all(A.scr);
        lv_obj_remove_flag(A.scr, LV_OBJ_FLAG_SCROLLABLE);
    }
    lv_obj_clean(A.scr);
    lv_obj_set_style_bg_color(A.scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(A.scr, LV_OPA_COVER, 0);

    ui_data_t v = view();
    if (A.screen == APP_SCREEN_DASH) {
        A.tv = lv_tileview_create(A.scr);
        lv_obj_remove_style_all(A.tv);
        lv_obj_set_pos(A.tv, 0, UI_STATUS_H);
        lv_obj_set_size(A.tv, UI_W, UI_H - UI_STATUS_H);
        lv_obj_set_style_bg_color(A.tv, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(A.tv, LV_OPA_COVER, 0);
        lv_obj_set_scrollbar_mode(A.tv, LV_SCROLLBAR_MODE_OFF);
        lv_obj_add_event_cb(A.tv, tv_event, LV_EVENT_ALL, NULL);

        A.cur_tile = 0;
        for (int p = 0; p < UI_PAGE_COUNT; p++) {
            if (p == UI_PAGE_DIESEL && !A.d.diesel) continue;   /* diesel profiles only */
            int i = A.n_tiles++;
            A.tile_page[i] = (ui_page_t)p;
            A.tiles[i] = lv_tileview_add_tile(A.tv, i, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
            lv_obj_remove_flag(A.tiles[i], LV_OBJ_FLAG_SCROLLABLE);
            if (p == (int)A.want_page) A.cur_tile = i;
        }
        lv_obj_update_layout(A.tv);
        lv_tileview_set_tile_by_index(A.tv, A.cur_tile, 0, LV_ANIM_OFF);
        for (int i = 0; i < A.n_tiles; i++) draw_tile(i);
    } else if (A.screen == APP_SCREEN_SETUP) {
        lv_obj_t *pg = ui_vehicle_setup(A.scr, &v);
        lv_obj_set_pos(pg, 0, UI_STATUS_H);
    } else {
        lv_obj_t *pg = ui_settings(A.scr, &v);
        lv_obj_set_pos(pg, 0, UI_STATUS_H);
    }

    A.sb_holder = lv_obj_create(A.scr);
    lv_obj_remove_style_all(A.sb_holder);
    lv_obj_remove_flag(A.sb_holder, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(A.sb_holder, UI_W, UI_STATUS_H);
    lv_obj_add_event_cb(A.sb_holder, holder_event, LV_EVENT_ALL, NULL);
    draw_status_bar();

    A.built = true;
    A.rebuild_pending = false;
    A.last_redraw = A.now;
}

/* ------------------------------------------------------------------ alerts */
/* Critical alert with 5 °F / 0.2 V of hysteresis so it doesn't flicker on the line. */
static bool over(const char *key, float v, float thr, float hyst)
{
    if (isnan(v)) return false;
    return v >= thr || (strcmp(A.crit_key, key) == 0 && v >= thr - hyst);
}

static const char *critical_alert(char *msg, size_t n, char *key)
{
    const ui_data_t *d = &A.d;
    key[0] = 0;
    if (over("atf", d->atf_pan_f, 245, 5)) {
        strcpy(key, "atf");
        snprintf(msg, n, "TRANS %d\xC2\xB0" "F \xE2\x80\x94 SLOW DOWN \xC2\xB7 %s",
                 (int)lroundf(d->atf_pan_f), A.make == 0 ? "USE S4" : "LOWER GEAR");
    } else if (over("conv", d->atf_conv_f, 255, 5)) {
        strcpy(key, "conv");
        snprintf(msg, n, "CONVERTER %d\xC2\xB0" "F \xE2\x80\x94 SLOW DOWN", (int)lroundf(d->atf_conv_f));
    } else if (over("cool", d->coolant_f, 230, 5)) {
        strcpy(key, "cool");
        snprintf(msg, n, "COOLANT %d\xC2\xB0" "F \xE2\x80\x94 PULL OVER SAFELY", (int)lroundf(d->coolant_f));
    } else if (d->diesel && over("egt", d->egt_f, 1250, 25)) {
        strcpy(key, "egt");
        snprintf(msg, n, "EXHAUST %d\xC2\xB0" "F \xE2\x80\x94 EASE OFF", (int)lroundf(d->egt_f));
    } else if (!isnan(d->battery_v) && (d->battery_v <= 11.8f ||
               (strcmp(A.crit_key, "batt") == 0 && d->battery_v <= 12.0f))) {
        strcpy(key, "batt");
        snprintf(msg, n, "BATTERY %.1f V \xE2\x80\x94 NOT CHARGING", (double)d->battery_v);
    }
    return key[0] ? msg : NULL;
}

static void set_banner(const char *key, const char *msg, ui_level_t level)
{
    if (!msg) {
        if (A.banner) { lv_obj_delete(A.banner); A.banner = NULL; A.banner_key[0] = 0; }
        return;
    }
    if (A.banner && (A.banner_level != level || strcmp(A.banner_key, key) != 0)) {
        lv_obj_delete(A.banner); A.banner = NULL;
    }
    if (!A.banner) {
        A.banner = ui_banner(A.scr, msg, level);
        A.banner_level = level;
        snprintf(A.banner_key, sizeof A.banner_key, "%s", key);
    } else {
        ui_banner_set_text(A.banner, msg);
    }
}

static void beeper(bool on)
{
    if (on != A.beeper_on && A.pf.set_beeper) A.pf.set_beeper(on);
    A.beeper_on = on;
}

static void run_alerts(void)
{
    char msg[96], key[16];
    const char *crit = critical_alert(msg, sizeof msg, key);
    bool snoozed = (int32_t)(A.now - A.snooze_until) < 0;

    if (crit && strcmp(key, A.crit_key) != 0) {   /* a new critical alert: un-snooze, beep */
        snoozed = false; A.snooze_until = A.now;
        A.beeping = true; A.beep_start = A.now;
    }
    snprintf(A.crit_key, sizeof A.crit_key, "%s", crit ? key : "");

    if (A.notice_hidden && (int32_t)(A.now - A.notice_hidden_until) >= 0) A.notice_hidden = false;
    bool toast_on = A.toast[0] && (int32_t)(A.now - A.toast_until) < 0;
    if (!toast_on) A.toast[0] = 0;
    bool notice_on = !A.notice_hidden && A.screen == APP_SCREEN_DASH &&
                     A.d.days_since_sync >= SYNC_NOTICE_DAYS;

    if (crit && !snoozed) set_banner(key, crit, UI_LEVEL_CRIT);
    else if (toast_on)    set_banner("toast", A.toast, UI_LEVEL_WARN);
    else if (notice_on) {
        char n[96];
        snprintf(n, sizeof n, "Not synced in %d days \xE2\x80\x94 park near home WiFi to upload trips",
                 A.d.days_since_sync);
        set_banner("sync", n, UI_LEVEL_WARN);
    } else set_banner("", NULL, UI_LEVEL_OK);

    /* beeper: 3 short beeps when an alert appears, repeated every minute until snoozed */
    if (crit && !snoozed && !A.beeping && A.now - A.beep_start >= BEEP_REPEAT_MS) {
        A.beeping = true; A.beep_start = A.now;
    }
    if (!crit || snoozed) A.beeping = false;
    if (A.beeping) {
        uint32_t t = A.now - A.beep_start;          /* on 150 / off 150, x3 */
        if (t >= 900) { A.beeping = false; beeper(false); }
        else beeper((t / 150) % 2 == 0);
    } else beeper(false);
}

/* ------------------------------------------------------------------ actions */
static void on_action(ui_action_t act, int arg)
{
    switch (act) {
    case UI_ACT_PICK_MAKE:
        A.pick_make = arg; A.rebuild_pending = true; break;
    case UI_ACT_USE_VEHICLE:
        A.make = A.pick_make;
        if (A.pf.save_vehicle) A.pf.save_vehicle(A.make);
        A.screen = APP_SCREEN_DASH; A.rebuild_pending = true; break;
    case UI_ACT_EDIT_TIRE:
        toast("Tire size editing comes with vehicle profiles (step 4)"); break;
    case UI_ACT_BACK:
        if (A.screen == APP_SCREEN_SETUP && A.make >= 0) A.screen = APP_SCREEN_SETTINGS;
        else if (A.screen == APP_SCREEN_SETTINGS) A.screen = APP_SCREEN_DASH;
        A.rebuild_pending = true; break;
    case UI_ACT_BANNER_CLOSE:
        if (A.toast[0]) A.toast[0] = 0;
        else { A.notice_hidden = true; A.notice_hidden_until = A.now + NOTICE_HIDE_MS; }
        break;
    case UI_ACT_BANNER_SNOOZE:
        A.snooze_until = A.now + SNOOZE_MS; A.beeping = false; break;
    case UI_ACT_SETTINGS_ROW:
        switch (arg) {
        case UI_ROW_VEHICLE:
            A.pick_make = A.make < 0 ? 0 : A.make;
            A.screen = APP_SCREEN_SETUP; A.rebuild_pending = true; break;
        case UI_ROW_NIGHT:
            A.night_mode = (A.night_mode + 1) % APP_NIGHT_COUNT;
            if (A.pf.save_night_mode) A.pf.save_night_mode(A.night_mode);
            A.rebuild_pending = true; break;
        case UI_ROW_DEMO:
            if (A.pf.next_demo_scenario) A.pf.next_demo_scenario();
            A.hist_len = 0; A.last_hist = A.now;   /* new scenario, fresh trends */
            A.rebuild_pending = true; break;
        case UI_ROW_TIRES:      toast("Tire size editing comes with vehicle profiles (step 4)"); break;
        case UI_ROW_UNITS:      toast("Metric units come with vehicle profiles (step 4)"); break;
        case UI_ROW_STAY_AWAKE:
        case UI_ROW_LOW_BATT:   toast("Power settings arrive with power management (step 5)"); break;
        case UI_ROW_WIFI:       toast("WiFi setup arrives with home sync (step 9)"); break;
        case UI_ROW_STORAGE:    toast("Trip storage arrives with the microSD log (step 5)"); break;
        default: break;
        }
        break;
    }
}

/* ------------------------------------------------------------------ public */
void app_init(const app_platform_t *platform, int saved_make, int night_mode)
{
    memset(&A, 0, sizeof A);
    if (platform) A.pf = *platform;
    A.make = saved_make;
    A.pick_make = saved_make < 0 ? 0 : saved_make;
    A.night_mode = (night_mode >= 0 && night_mode < APP_NIGHT_COUNT) ? night_mode : APP_NIGHT_AUTO;
    A.screen = saved_make < 0 ? APP_SCREEN_SETUP : APP_SCREEN_DASH;
    A.want_page = UI_PAGE_VITALS;
    ui_set_action_cb(on_action);
}

void app_update(const ui_data_t *d, uint32_t now_ms)
{
    A.now = now_ms;
    A.d = *d;
    if (!A.have_data) { A.have_data = true; A.last_hist = now_ms; hist_push(); }
    if (now_ms - A.last_hist >= HIST_PERIOD_MS) { A.last_hist = now_ms; hist_push(); }

    if (A.hist_len == 0) hist_push();
    if (!A.built || A.rebuild_pending || night_active() != A.built_night ||
        (A.screen == APP_SCREEN_DASH && A.d.diesel != A.built_diesel)) {
        build_all();
    } else if (A.screen == APP_SCREEN_DASH && now_ms - A.last_redraw >= REDRAW_MS) {
        A.last_redraw = now_ms;
        draw_status_bar();
        if (!A.scrolling)   /* the visible page and its neighbours, so a swipe shows fresh data */
            for (int i = A.cur_tile - 1; i <= A.cur_tile + 1; i++) draw_tile(i);
    }

    /* hold the status bar for 1 s: settings */
    if (A.holding && !A.hold_fired && now_ms - A.hold_start >= SETTINGS_HOLD_MS) {
        A.hold_fired = true; A.holding = false;
        A.screen = APP_SCREEN_SETTINGS;
        build_all();
    }
    run_alerts();
}

app_screen_t app_screen(void)       { return A.screen; }
ui_page_t    app_current_page(void) { return A.n_tiles ? A.tile_page[A.cur_tile] : UI_PAGE_VITALS; }
bool         app_night_active(void) { return night_active(); }
