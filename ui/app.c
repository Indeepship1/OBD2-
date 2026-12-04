// obd2-sensor app layer. See app.h.
#include "app.h"
#include "profiles.h"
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
#define MAX_CHIPS        12

static struct {
    app_platform_t pf;
    int  prof;                      /* chosen profile, -1 = none yet */
    int  pick;                      /* highlighted on the setup screen */
    int  chip_make;                 /* setup chips: -1 = list of makes, else that make's models */
    int  tire_orig, tire_now;       /* indices into the tire list */
    int  night_mode;
    bool metric;
    app_screen_t screen, tires_back;

    ui_data_t d;                    /* latest snapshot (strings owned by caller) */
    ui_data_t v;                    /* snapshot as drawn */
    uint32_t now;
    bool have_data;

    /* VIN suggestion */
    bool vin_done; prof_vin_t vin;

    /* gear */
    bool low_range;

    /* setup chips */
    const char *chips[MAX_CHIPS]; int chip_prof[MAX_CHIPS]; int n_chips, chip_sel;
    char setup_sub[96], setup_caption[32], chips_caption[40];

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

/* ------------------------------------------------------------------ profile helpers */
static const profile_t *cur(void) { return prof_get(A.prof >= 0 ? A.prof : prof_generic(false)); }

static void apply_limits(void)
{
    const profile_t *p = cur();
    ui_limits_t l = { p->atf_warn, p->atf_crit, p->conv_warn, p->conv_crit,
                      p->cool_warn, p->cool_crit, p->egt_warn, p->egt_crit };
    ui_set_limits(&l);
}

static int first_model(int make)
{
    for (int i = 0; i < prof_count(); i++) if (prof_get(i)->make == make) return i;
    return prof_generic(false);
}

static void set_tires_from_profile(const profile_t *p, bool also_now)
{
    if (p->stock_tire) {
        int t = prof_tire_find(p->stock_tire);
        A.tire_orig = t >= 0 ? t : prof_tire_nearest(prof_tire_diameter(p->stock_tire));
    }
    if (also_now) A.tire_now = A.tire_orig;
}

static void save_tires(void)
{
    if (!A.pf.save_str) return;
    A.pf.save_str("tire_orig", prof_tire_name(A.tire_orig));
    A.pf.save_str("tire_now", prof_tire_name(A.tire_now));
}

/* fill the setup chips: makes, or the models of chip_make */
static void build_chips(void)
{
    A.n_chips = 0; A.chip_sel = -1;
    const profile_t *pp = prof_get(A.pick);
    if (A.chip_make < 0) {
        for (int m = 0; m < prof_make_count() && A.n_chips < MAX_CHIPS; m++) {
            A.chips[A.n_chips] = prof_make_name(m);
            A.chip_prof[A.n_chips] = -1 - m;            /* negative: a make */
            if (pp && pp->make == m) A.chip_sel = A.n_chips;
            A.n_chips++;
        }
        return;
    }
    for (int i = 0; i < prof_count() && A.n_chips < MAX_CHIPS; i++) {
        if (prof_get(i)->make != A.chip_make) continue;
        A.chips[A.n_chips] = prof_get(i)->chip;
        A.chip_prof[A.n_chips] = i;
        if (i == A.pick) A.chip_sel = A.n_chips;
        A.n_chips++;
    }
}

static void suggest_from_vin(void)
{
    if (A.vin.profile >= 0) { A.pick = A.vin.profile; A.chip_make = -1; }
    else if (A.vin.make >= 0) { A.pick = first_model(A.vin.make); A.chip_make = A.vin.make; }
    if (A.prof < 0) set_tires_from_profile(prof_get(A.pick), A.tire_now == A.tire_orig);
}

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

static bool diesel_active(void) { return cur()->diesel || A.d.diesel; }

static float tire_in(int i) { return prof_tire_diameter(prof_tire_name(i)); }

/* the snapshot as the builders should see it */
static ui_data_t view(void)
{
    ui_data_t v = A.d;
    const profile_t *p = cur();
    v.night = night_active();
    v.metric = A.metric;
    v.diesel = diesel_active();
    v.vehicle_name = A.prof >= 0 ? p->name : "Not set";
    v.night_mode_text = night_text();
    if (!A.pf.next_demo_scenario) v.demo_text = NULL;

    /* tires: the ECU's speed assumes the original tire */
    v.tire_orig = prof_tire_name(A.tire_orig); v.tire_orig_in = tire_in(A.tire_orig);
    v.tire_now = prof_tire_name(A.tire_now);   v.tire_now_in = tire_in(A.tire_now);
    if (!isnan(A.d.dash_mph)) v.true_mph = A.d.dash_mph * v.tire_now_in / v.tire_orig_in;

    /* gear and 4LO from rpm when the profile has full gearing; otherwise unknown */
    if (prof_has_gearing(p)) {
        prof_gear_t g = prof_gear(p, A.d.rpm, A.d.dash_mph, A.low_range);
        A.low_range = g.low_range;
        v.gear = g.gear;
        v.low_range = p->low_range > 0 && A.low_range;
    } else {
        v.gear = 0;
        v.low_range = false;
    }

    /* setup screen */
    build_chips();
    const profile_t *pk = prof_get(A.pick);
    bool vin_model = A.vin.profile >= 0 && A.vin.profile == A.pick;
    bool vin_make = A.vin.make >= 0 && pk && A.vin.make == pk->make;
    snprintf(A.setup_caption, sizeof A.setup_caption, "%s",
             vin_model ? "DETECTED FROM VIN" : A.d.vin ? "SELECTED" : "CHOOSE YOUR VEHICLE");
    if (pk && vin_make && A.vin.year) snprintf(A.setup_sub, sizeof A.setup_sub, "%d \xC2\xB7 %s", A.vin.year, pk->detail);
    else snprintf(A.setup_sub, sizeof A.setup_sub, "%s", pk ? pk->detail : "");
    v.setup_caption = A.setup_caption;
    v.setup_name = pk ? pk->name : "";
    v.setup_sub = A.setup_sub;
    v.setup_note = pk ? pk->note : "";
    v.chips = A.chips; v.n_chips = A.n_chips; v.chip_sel = A.chip_sel;
    v.chips_back = A.chip_make >= 0;
    if (A.chip_make >= 0) {
        snprintf(A.chips_caption, sizeof A.chips_caption, "%s MODELS", prof_make_name(A.chip_make));
        for (char *c = A.chips_caption; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
        v.chips_caption = A.chips_caption;
    }
    v.setup_first_boot = A.prof < 0;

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
static const char *screen_title(void)
{
    switch (A.screen) {
    case APP_SCREEN_SETUP: return "VEHICLE SETUP";
    case APP_SCREEN_TIRES: return "TIRE SIZE";
    default:               return "SETTINGS";
    }
}

static void draw_status_bar(void)
{
    if (!A.sb_holder) return;
    lv_obj_clean(A.sb_holder);
    lv_obj_t *bar;
    if (A.screen == APP_SCREEN_DASH) {
        ui_page_t p = A.n_tiles ? A.tile_page[A.cur_tile] : UI_PAGE_VITALS;
        bar = ui_status_bar(A.sb_holder, ui_page_title(p), A.cur_tile, A.n_tiles, &A.v);
        ui_make_unclickable(bar);   /* presses land on the holder (hold for settings) */
    } else {
        bar = ui_status_bar_ex(A.sb_holder, screen_title(), -1, 0, &A.v,
                               !(A.screen == APP_SCREEN_SETUP && A.prof < 0));
    }
    (void)bar;
}

static void draw_tile(int i)
{
    if (i < 0 || i >= A.n_tiles) return;
    lv_obj_clean(A.tiles[i]);
    ui_page(A.tiles[i], A.tile_page[i], &A.v);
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
    A.built_diesel = diesel_active();
    A.banner = NULL; A.banner_key[0] = 0;
    A.sb_holder = A.tv = NULL;
    A.n_tiles = 0;
    A.v = view();

    if (!A.scr) {
        A.scr = lv_screen_active();
        lv_obj_remove_style_all(A.scr);
        lv_obj_remove_flag(A.scr, LV_OBJ_FLAG_SCROLLABLE);
    }
    lv_obj_clean(A.scr);
    lv_obj_set_style_bg_color(A.scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(A.scr, LV_OPA_COVER, 0);

    if (A.screen == APP_SCREEN_DASH) {
        A.tv = lv_tileview_create(A.scr);
        lv_obj_remove_style_all(A.tv);
        lv_obj_set_pos(A.tv, 0, UI_STATUS_H);
        lv_obj_set_size(A.tv, UI_W, UI_H - UI_STATUS_H);
        lv_obj_set_style_bg_color(A.tv, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(A.tv, LV_OPA_COVER, 0);
        lv_obj_set_scrollbar_mode(A.tv, LV_SCROLLBAR_MODE_OFF);
        /* no rubber-band bounce at the first/last page: while it settles, the next swipe is lost */
        lv_obj_remove_flag(A.tv, LV_OBJ_FLAG_SCROLL_ELASTIC);
        lv_obj_add_event_cb(A.tv, tv_event, LV_EVENT_ALL, NULL);

        A.cur_tile = 0;
        for (int p = 0; p < UI_PAGE_COUNT; p++) {
            if (p == UI_PAGE_DIESEL && !A.built_diesel) continue;   /* diesel trucks only */
            int i = A.n_tiles++;
            A.tile_page[i] = (ui_page_t)p;
            A.tiles[i] = lv_tileview_add_tile(A.tv, i, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
            lv_obj_remove_flag(A.tiles[i], LV_OBJ_FLAG_SCROLLABLE);
            if (p == (int)A.want_page) A.cur_tile = i;
        }
        lv_obj_update_layout(A.tv);
        lv_tileview_set_tile_by_index(A.tv, A.cur_tile, 0, LV_ANIM_OFF);
        for (int i = 0; i < A.n_tiles; i++) draw_tile(i);
    } else {
        lv_obj_t *pg = A.screen == APP_SCREEN_SETUP ? ui_vehicle_setup(A.scr, &A.v)
                     : A.screen == APP_SCREEN_TIRES ? ui_tires(A.scr, &A.v)
                     : ui_settings(A.scr, &A.v);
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
/* Critical alert with hysteresis so it doesn't flicker on the line. */
static bool over(const char *key, float v, float thr, float hyst)
{
    if (isnan(v) || thr <= 0) return false;
    return v >= thr || (strcmp(A.crit_key, key) == 0 && v >= thr - hyst);
}

static const char *critical_alert(char *msg, size_t n, char *key)
{
    const ui_data_t *d = &A.d;
    const profile_t *p = cur();
    const char *u = ui_temp_unit(A.metric);
    key[0] = 0;
    if (over("atf", d->atf_pan_f, p->atf_crit, 5)) {
        strcpy(key, "atf");
        snprintf(msg, n, "TRANS %d%s \xE2\x80\x94 SLOW DOWN \xC2\xB7 %s",
                 (int)lroundf(ui_temp(d->atf_pan_f, A.metric)), u, p->shift_advice);
    } else if (over("conv", d->atf_conv_f, p->conv_crit, 5)) {
        strcpy(key, "conv");
        snprintf(msg, n, "CONVERTER %d%s \xE2\x80\x94 SLOW DOWN", (int)lroundf(ui_temp(d->atf_conv_f, A.metric)), u);
    } else if (over("cool", d->coolant_f, p->cool_crit, 5)) {
        strcpy(key, "cool");
        snprintf(msg, n, "COOLANT %d%s \xE2\x80\x94 PULL OVER SAFELY", (int)lroundf(ui_temp(d->coolant_f, A.metric)), u);
    } else if (diesel_active() && over("egt", d->egt_f, p->egt_crit, 25)) {
        strcpy(key, "egt");
        snprintf(msg, n, "EXHAUST %d%s \xE2\x80\x94 EASE OFF", (int)lroundf(ui_temp(d->egt_f, A.metric)), u);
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
static void open_setup(void)
{
    A.pick = A.prof >= 0 ? A.prof : A.pick;
    A.chip_make = -1;
    A.screen = APP_SCREEN_SETUP;
    A.rebuild_pending = true;
}

static void on_action(ui_action_t act, int arg)
{
    switch (act) {
    case UI_ACT_PICK_CHIP:
        if (arg != 255 && (arg < 0 || arg >= A.n_chips)) break;
        if (arg == 255) A.chip_make = -1;                                /* "ALL MAKES" link */
        else if (A.chip_prof[arg] < 0) {                                  /* a make: show its models */
            A.chip_make = -1 - A.chip_prof[arg];
            const profile_t *pk = prof_get(A.pick);
            if (!pk || pk->make != A.chip_make) A.pick = first_model(A.chip_make);
        } else A.pick = A.chip_prof[arg];
        if (A.prof < 0) {   /* first boot: follow the stock size unless the owner changed "now" */
            bool now_is_stock = A.tire_now == A.tire_orig;
            set_tires_from_profile(prof_get(A.pick), now_is_stock);
        }
        A.rebuild_pending = true;
        break;
    case UI_ACT_USE_VEHICLE: {
        bool first = A.prof < 0;
        bool changed = A.pick != A.prof;
        A.prof = A.pick;
        if (changed && !first) set_tires_from_profile(cur(), false);   /* new truck: its stock size */
        if (changed) A.low_range = false;
        save_tires();
        apply_limits();
        if (A.pf.save_str) A.pf.save_str("profile", cur()->id);
        A.screen = APP_SCREEN_DASH; A.rebuild_pending = true;
        break; }
    case UI_ACT_EDIT_TIRE:
        A.tires_back = A.screen; A.screen = APP_SCREEN_TIRES; A.rebuild_pending = true; break;
    case UI_ACT_TIRE_STEP: {
        int *t = arg < 2 ? &A.tire_orig : &A.tire_now;
        int nt = *t + ((arg & 1) ? 1 : -1);
        if (nt >= 0 && nt < prof_tire_count()) *t = nt;
        save_tires();
        A.rebuild_pending = true;
        break; }
    case UI_ACT_BACK:
        if (A.screen == APP_SCREEN_TIRES) A.screen = A.tires_back;
        else if (A.screen == APP_SCREEN_SETUP && A.prof >= 0) A.screen = APP_SCREEN_SETTINGS;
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
        case UI_ROW_VEHICLE: open_setup(); break;
        case UI_ROW_TIRES:
            A.tires_back = APP_SCREEN_SETTINGS; A.screen = APP_SCREEN_TIRES; A.rebuild_pending = true; break;
        case UI_ROW_UNITS:
            A.metric = !A.metric;
            if (A.pf.save_int) A.pf.save_int("metric", A.metric);
            A.rebuild_pending = true; break;
        case UI_ROW_NIGHT:
            A.night_mode = (A.night_mode + 1) % APP_NIGHT_COUNT;
            if (A.pf.save_int) A.pf.save_int("night", A.night_mode);
            A.rebuild_pending = true; break;
        case UI_ROW_DEMO:
            if (A.pf.next_demo_scenario) A.pf.next_demo_scenario();
            A.hist_len = 0; A.last_hist = A.now;   /* new scenario, fresh trends */
            A.rebuild_pending = true; break;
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
void app_init(const app_platform_t *platform, const app_config_t *cfg)
{
    memset(&A, 0, sizeof A);
    if (platform) A.pf = *platform;
    app_config_t none = { 0 };
    if (!cfg) cfg = &none;

    A.prof = prof_find(cfg->profile);
    A.pick = A.prof >= 0 ? A.prof : prof_generic(false);
    A.chip_make = -1;
    A.night_mode = (cfg->night_mode >= 0 && cfg->night_mode < APP_NIGHT_COUNT) ? cfg->night_mode : APP_NIGHT_AUTO;
    A.metric = cfg->metric;

    set_tires_from_profile(prof_get(A.pick), true);
    int t;
    if ((t = prof_tire_find(cfg->tire_orig)) >= 0) A.tire_orig = t;
    if ((t = prof_tire_find(cfg->tire_now)) >= 0) A.tire_now = t;
    else if (A.prof >= 0) A.tire_now = A.tire_orig;

    apply_limits();
    A.screen = A.prof < 0 ? APP_SCREEN_SETUP : APP_SCREEN_DASH;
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

    /* first VIN read: decode it, and suggest a vehicle while the picker is up */
    if (!A.vin_done && d->vin) {
        A.vin_done = true;
        A.vin = prof_from_vin(d->vin);
        if (A.prof < 0) { suggest_from_vin(); A.rebuild_pending = true; }
    }

    if (!A.built || A.rebuild_pending || night_active() != A.built_night ||
        (A.screen == APP_SCREEN_DASH && diesel_active() != A.built_diesel)) {
        build_all();
    } else if (A.screen == APP_SCREEN_DASH && now_ms - A.last_redraw >= REDRAW_MS) {
        A.last_redraw = now_ms;
        A.v = view();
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

app_screen_t     app_screen(void)         { return A.screen; }
ui_page_t        app_current_page(void)   { return A.n_tiles ? A.tile_page[A.cur_tile] : UI_PAGE_VITALS; }
bool             app_night_active(void)   { return night_active(); }
int              app_profile(void)        { return A.prof; }
int              app_picked_profile(void) { return A.pick; }
const ui_data_t *app_view(void)           { return &A.v; }
