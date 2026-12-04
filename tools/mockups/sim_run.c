// Step 3 desktop test: runs the real app layer (ui/app.c) on simulated data
// with a scripted finger, using fake time, and checks that taps, swipes,
// alerts and night mode behave. Saves screenshots along the way.
//   make simrun    -> out/s3-*.png, exit code 0 if every check passed
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "app.h"
#include "sim.h"
#include "profiles.h"
#include <math.h>

static uint16_t fb[UI_W * UI_H];
static lv_display_t *disp;
static uint32_t now_ms;
static int fails;

/* ------------------------------------------------------------ display + time */
static uint32_t tick(void) { return now_ms; }

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    const uint16_t *src = (const uint16_t *)px;
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; y++)
        memcpy(&fb[y * UI_W + a->x1], &src[(y - a->y1) * w], w * 2);
    lv_display_flush_ready(d);
}

static void shot(const char *name)
{
    lv_refr_now(disp);
    char path[256];
    snprintf(path, sizeof path, "out/%s.ppm", name);
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", UI_W, UI_H);
    for (int i = 0; i < UI_W * UI_H; i++) {
        uint16_t c = fb[i];
        uint8_t rgb[3] = { (uint8_t)(((c >> 11) & 0x1F) * 255 / 31),
                           (uint8_t)(((c >> 5) & 0x3F) * 255 / 63),
                           (uint8_t)((c & 0x1F) * 255 / 31) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("  wrote %s\n", path);
}

/* ------------------------------------------------------------ scripted finger */
static int fx, fy; static bool fdown;
static void read_cb(lv_indev_t *i, lv_indev_data_t *data)
{
    (void)i;
    data->point.x = fx; data->point.y = fy;
    data->state = fdown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static bool beeper_on; static int beeps;
static void set_beeper(bool on) { if (on && !beeper_on) beeps++; beeper_on = on; }
static char saved_profile[48], saved_tire_now[24];
static int saved_night = -1, saved_metric = -1;
static void save_str(const char *k, const char *v)
{
    if (!strcmp(k, "profile")) snprintf(saved_profile, sizeof saved_profile, "%s", v);
    if (!strcmp(k, "tire_now")) snprintf(saved_tire_now, sizeof saved_tire_now, "%s", v);
}
static void save_int(const char *k, int v)
{
    if (!strcmp(k, "night")) saved_night = v;
    if (!strcmp(k, "metric")) saved_metric = v;
}
static void next_demo(void) { sim_next_scenario(now_ms); }

/* advance fake time, feeding data every 100 ms like the firmware loop */
static void run(uint32_t ms)
{
    static ui_data_t d;
    for (uint32_t t = 0; t < ms; t += 10) {
        now_ms += 10;
        if (now_ms % 100 == 0) { sim_step(&d, now_ms); app_update(&d, now_ms); }
        lv_timer_handler();
    }
}

static void tap(int x, int y)   { fx = x; fy = y; fdown = true; run(80); fdown = false; run(300); }
static void hold(int x, int y, uint32_t ms) { fx = x; fy = y; fdown = true; run(ms); fdown = false; run(300); }

/* drag in 20 ms steps; if mid_shot, take a screenshot halfway while still touching */
static void drag(int x0, int y0, int x1, int y1, uint32_t ms, const char *mid_shot)
{
    int steps = ms / 20;
    fx = x0; fy = y0; fdown = true; run(40);
    for (int s = 1; s <= steps; s++) {
        fx = x0 + (x1 - x0) * s / steps; fy = y0 + (y1 - y0) * s / steps;
        run(20);
        if (mid_shot && s == steps / 2) shot(mid_shot);
    }
    fdown = false; run(800);
}

static void check(bool ok, const char *what)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) fails++;
}

/* find the nth label showing exactly `txt` on the active screen */
static lv_obj_t *find_rec(lv_obj_t *o, const char *txt, int *nth)
{
    if (lv_obj_check_type(o, &lv_label_class) && strcmp(lv_label_get_text(o), txt) == 0) {
        if ((*nth)-- == 0) return o;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *r = find_rec(lv_obj_get_child(o, i), txt, nth);
        if (r) return r;
    }
    return NULL;
}
static lv_obj_t *prefix_rec(lv_obj_t *o, const char *pre)
{
    if (lv_obj_check_type(o, &lv_label_class) && strncmp(lv_label_get_text(o), pre, strlen(pre)) == 0) return o;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t *r = prefix_rec(lv_obj_get_child(o, i), pre);
        if (r) return r;
    }
    return NULL;
}
static lv_obj_t *prefix_on_screen(const char *pre) { return prefix_rec(lv_screen_active(), pre); }
static lv_obj_t *find_text(const char *txt, int nth) { return find_rec(lv_screen_active(), txt, &nth); }
static bool on_screen(const char *txt) { return find_text(txt, 0) != NULL; }

/* tap the middle of the nth label with this text (scrolling it into view first) */
static bool tap_text(const char *txt, int nth)
{
    lv_obj_t *l = find_text(txt, nth);
    if (!l) { printf("  (no \"%s\" on screen)\n", txt); return false; }
    lv_obj_scroll_to_view_recursive(l, LV_ANIM_OFF);
    lv_area_t a; lv_obj_get_coords(l, &a);
    tap((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2);
    return true;
}
static void settings_row(const char *label) { tap_text(label, 0); }
static void open_settings(void) { hold(400, 26, 1300); }
static void back(void) { tap(60, 26); }

static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

/* expected rpm for the simulated Tacoma (matches sim.c) */
static float tacoma_rpm(int gear, float mph, bool low, float slip)
{
    static const float g[] = { 3.600f, 2.090f, 1.488f, 1.000f, 0.687f, 0.580f };
    return mph * 1056.f / ((float)M_PI * 30.61f) * 3.909f * g[gear - 1] * (low ? 2.566f : 1) * (1 + slip);
}

static void profile_checks(void)
{
    printf("profiles\n");
    int n = prof_count(), bad = 0;
    for (int i = 0; i < n; i++) {
        const profile_t *p = prof_get(i);
        for (int j = 0; j < i; j++) if (!strcmp(prof_get(j)->id, p->id)) { printf("  duplicate id %s\n", p->id); bad++; }
        if (p->make < 0 || p->make >= prof_make_count()) { printf("  bad make %s\n", p->id); bad++; }
        for (int g = 1; g < p->n_gears; g++) if (!(p->gears[g] < p->gears[g - 1])) { printf("  gears not descending %s\n", p->id); bad++; }
        if (!(p->atf_warn < p->atf_crit && p->cool_warn < p->cool_crit && p->conv_warn < p->conv_crit)) { printf("  limits %s\n", p->id); bad++; }
        if (p->diesel && !(p->egt_warn > 0 && p->egt_warn < p->egt_crit)) { printf("  diesel EGT limits %s\n", p->id); bad++; }
        if (p->stock_tire && prof_tire_diameter(p->stock_tire) <= 0) { printf("  stock tire %s\n", p->id); bad++; }
        if (strlen(p->chip) > 24 || strlen(p->note) > 56) { printf("  text too long %s\n", p->id); bad++; }
        for (int x = 0; x < p->n_xpids; x++)
            if (!p->xpids[x].tx[0] || !(p->xpids[x].min_ok < p->xpids[x].max_ok)) { printf("  xpid %s\n", p->id); bad++; }
    }
    check(bad == 0, "profile table is consistent");
    for (int m = 0; m < prof_make_count(); m++) {
        int c = 0;
        for (int i = 0; i < n; i++) c += prof_get(i)->make == m;
        if (c < 1 || c > 11) bad++;
    }
    check(bad == 0, "every make has 1-11 models (fits the chip list)");
    check(prof_find("toyota-tacoma-3g") >= 0 && prof_generic(false) >= 0 && prof_generic(true) >= 0, "Tacoma and generic profiles exist");

    check(prof_vin_year('L') == 2020 && prof_vin_year('A') == 2010 && prof_vin_year('Y') == 2030 &&
          prof_vin_year('1') == 2031 && prof_vin_year('I') == 0, "VIN model-year letters");
    prof_vin_t v = prof_from_vin("3TMCZ5AN0LM000001");
    check(v.profile == prof_find("toyota-tacoma-3g") && v.year == 2020 && v.make == 0, "VIN 3TM...L -> 2020 Tacoma");
    v = prof_from_vin("3TMCZ5AN0RM000001");
    check(v.profile == -1 && v.make == 0 && v.year == 2024, "2024 Tacoma VIN -> Toyota, model not assumed (new generation)");
    v = prof_from_vin("1FTFW1E50LFA00001");
    check(v.make == 1 && v.profile == -1 && v.year == 2020, "Ford VIN -> make only");
    v = prof_from_vin("1C6JJTAG0LL000001");
    check(v.profile == prof_find("jeep-gladiator"), "Gladiator VIN is Jeep, not Ram");
    v = prof_from_vin("bad");
    check(v.make == -1 && v.profile == -1 && v.year == 0, "short VIN ignored");

    check(near(prof_tire_diameter("285/70R17"), 32.71f, 0.01f) && near(prof_tire_diameter("LT265/70R17"), 31.61f, 0.01f) &&
          near(prof_tire_diameter("35x12.50R17"), 35.f, 0.01f) && prof_tire_diameter("junk") == 0, "tire diameters");
    bool sorted = true;
    for (int i = 1; i < prof_tire_count(); i++)
        if (prof_tire_diameter(prof_tire_name(i)) < prof_tire_diameter(prof_tire_name(i - 1))) sorted = false;
    check(sorted && prof_tire_find("285/70R17") >= 0 && prof_tire_find("265/70R16") >= 0, "tire list sorted, has stock and owner sizes");

    const profile_t *t = prof_get(prof_find("toyota-tacoma-3g"));
    prof_gear_t g = prof_gear(t, tacoma_rpm(6, 65, false, 0.01f), 65, false);
    check(g.gear == 6 && !g.low_range && g.sure, "gear: 65 mph in 6th");
    g = prof_gear(t, tacoma_rpm(2, 25, false, 0.10f), 25, false);
    check(g.gear == 2 && !g.low_range, "gear: 2nd with converter slip");
    g = prof_gear(t, tacoma_rpm(1, 3, true, 0.05f), 3, false);
    check(g.gear == 1 && g.low_range && g.sure, "gear: 4LO 1st detected");
    float amb = tacoma_rpm(3, 30, false, 0.02f);   /* 4LO 6th has the same ratio as 4HI 3rd */
    check(prof_gear(t, amb, 30, false).gear == 3 && prof_gear(t, amb, 30, true).gear == 6 &&
          !prof_gear(t, amb, 30, true).sure, "gear: ambiguous ratio keeps the current range");
    check(prof_gear(t, 2455, 65, false).gear == 0, "gear: no match -> unknown");
    check(!prof_gear(t, 5000, 65, false).low_range, "gear: never 4LO at 65 mph");
    check(!prof_has_gearing(prof_get(prof_find("ford-f150-13g"))), "Ford F-150: gear readout off (axle varies)");
}

int main(void)
{
    profile_checks();

    lv_init();
    lv_tick_set_cb(tick);
    disp = lv_display_create(UI_W, UI_H);
    static uint16_t buf[UI_W * UI_H];
    lv_display_set_buffers(disp, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_indev_t *ind = lv_indev_create();
    lv_indev_set_type(ind, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(ind, read_cb);

    app_platform_t pf = { save_str, save_int, set_beeper, next_demo };
    app_config_t cfg = { NULL, NULL, NULL, APP_NIGHT_OFF, false };   /* first boot, day theme */
    sim_set_scenario(SIM_HIGHWAY, 0);
    app_init(&pf, &cfg);
    run(500);

    printf("first boot\n");
    int tacoma = prof_find("toyota-tacoma-3g");
    check(app_screen() == APP_SCREEN_SETUP, "first boot opens vehicle setup");
    check(app_picked_profile() == tacoma && on_screen("DETECTED FROM VIN"), "VIN suggests the 2020 Tacoma");
    shot("s4-01-first-boot-vin");
    tap_text("Ford", 0);
    check(on_screen("F-150 2015+") && on_screen("ALL MAKES") && on_screen("FORD MODELS"), "tapping a make shows its models");
    tap_text("Super Duty diesel", 0);
    check(app_picked_profile() == prof_find("ford-superduty-diesel"), "picking a model");
    shot("s4-02-ford-models");
    tap_text("ALL MAKES", 0);
    tap_text("Toyota", 0);
    check(app_picked_profile() == tacoma, "back to Toyota picks the Tacoma");

    printf("tires\n");
    tap_text("TAP TO CHANGE", 0);
    check(app_screen() == APP_SCREEN_TIRES && on_screen("265/70R16"), "tire screen opens with the stock size");
    int steps = prof_tire_find("285/70R17") - prof_tire_find("265/70R16");
    for (int i = 0; i < steps; i++) tap_text("+", 1);   /* "now" bigger */
    check(on_screen("285/70R17"), "stepped to 285/70R17");
    shot("s4-03-tires");
    back();
    check(app_screen() == APP_SCREEN_SETUP, "back returns to setup");
    shot("s4-04-setup-with-tires");
    tap_text("USE THIS", 0);
    run(600);
    check(app_screen() == APP_SCREEN_DASH, "USE THIS opens the dashboard");
    check(!strcmp(saved_profile, "toyota-tacoma-3g") && !strcmp(saved_tire_now, "285/70R17"), "profile and tire saved");
    const ui_data_t *v = app_view();
    check(near(v->true_mph, v->dash_mph * 32.71f / 30.61f, 0.3f), "true speed corrected for the tires");
    check(v->gear == 6 && !v->low_range, "gear 6 worked out from rpm");
    shot("s4-05-vitals");

    printf("swipe\n");
    drag(620, 260, 180, 260, 320, "s4-06-mid-swipe");
    check(app_current_page() == UI_PAGE_TOW, "swipe left goes Vitals -> Tow");
    drag(150, 260, 650, 260, 320, NULL);
    check(app_current_page() == UI_PAGE_VITALS, "swipe right goes back to Vitals");
    drag(620, 260, 480, 260, 300, NULL);
    check(app_current_page() == UI_PAGE_VITALS, "short drag snaps back");
    for (int i = 0; i < 6; i++) drag(620, 260, 180, 260, 320, NULL);
    check(app_current_page() == UI_PAGE_DIAG, "last page is Diagnostics (no Diesel page on gas truck)");
    for (int i = 0; i < 6; i++) drag(150, 260, 650, 260, 320, NULL);
    check(app_current_page() == UI_PAGE_VITALS, "back to first page");

    printf("settings\n");
    tap(400, 26);
    check(app_screen() == APP_SCREEN_DASH, "a quick tap on the status bar does nothing");
    open_settings();
    check(app_screen() == APP_SCREEN_SETTINGS, "holding the status bar opens settings");
    settings_row("Units");
    check(saved_metric == 1 && on_screen("\xC2\xB0" "C \xC2\xB7 km/h \xC2\xB7 bar"), "units switch to metric");
    shot("s4-07-settings-metric");
    back();
    run(800);
    check(on_screen("\xC2\xB0" "C") && on_screen("km/h"), "dashboard shows metric");
    shot("s4-08-vitals-metric");
    open_settings();
    settings_row("Units");
    settings_row("Stay awake after shutoff");
    shot("s4-09-toast");
    settings_row("Demo data");                         /* -> towing */
    check(strcmp(sim_scenario_name(), "Towing up a grade") == 0, "demo row switches scenario");
    back();
    check(app_screen() == APP_SCREEN_DASH, "back arrow returns to dashboard");
    drag(620, 260, 180, 260, 320, NULL);               /* to Tow */

    printf("towing alert\n");
    int beeps0 = beeps;
    run(100 * 1000);
    shot("s4-10-tow-warming");
    run(80 * 1000);
    check(prefix_on_screen("TRANS 2") && prefix_on_screen("TRANS 2") != NULL, "red banner: trans temperature, Tacoma advice");
    check(strstr(lv_label_get_text(prefix_on_screen("TRANS 2")), "USE S4") != NULL, "banner uses the profile's shift advice");
    shot("s4-11-tow-critical");
    check(beeps - beeps0 >= 3, "critical alert beeps");
    drag(400, 90, 400, 260, 250, NULL);                /* swipe the banner down */
    int beeps1 = beeps;
    run(30 * 1000);
    check(beeps == beeps1, "snoozed alert stays quiet");

    printf("night\n");
    open_settings();
    settings_row("Night mode");                        /* Off -> Auto (4:15 PM: still day) */
    settings_row("Night mode");                        /* Auto -> Always on */
    check(app_night_active() && saved_night == APP_NIGHT_ON, "night mode on and saved");
    back();
    shot("s4-12-tow-night");
    open_settings();
    settings_row("Night mode");                        /* -> Off */

    printf("trail\n");
    settings_row("Demo data");                         /* -> trail */
    back();
    run(3000);
    v = app_view();
    check(v->low_range && (v->gear == 1 || v->gear == 2), "4LO detected from rpm on the trail");
    drag(620, 260, 180, 260, 320, NULL);                /* Tow -> Trail */
    check(app_current_page() == UI_PAGE_TRAIL, "on the Trail page");
    shot("s4-13-trail-4lo");

    printf("diesel truck\n");
    open_settings();
    settings_row("Demo data");                         /* -> diesel data */
    settings_row("Vehicle");
    check(app_screen() == APP_SCREEN_SETUP, "settings -> vehicle opens setup");
    tap_text("Ford", 0);
    tap_text("Super Duty diesel", 0);
    tap_text("USE THIS", 0);
    run(1500);
    check(app_profile() == prof_find("ford-superduty-diesel") && !strcmp(saved_profile, "ford-superduty-diesel"), "switched to Super Duty diesel");
    for (int i = 0; i < 6; i++) drag(620, 260, 180, 260, 320, NULL);   /* past the last page */
    drag(150, 260, 650, 260, 320, NULL);               /* Diag -> Diesel, straight after */
    check(app_current_page() == UI_PAGE_DIESEL, "diesel profile adds the Diesel page");
    check(app_view()->gear == 0, "no gear readout without full gearing data");
    shot("s4-14-diesel");

    printf("not synced\n");
    open_settings();
    settings_row("Demo data");                         /* -> not synced */
    back();
    run(1500);
    shot("s4-15-not-synced");
    tap(400, 82);                                      /* tap the notice to hide it */
    run(1000);
    check(!on_screen("\xC3\x97"), "notice closes on tap");

    printf("\n%s (%d failed)\n", fails ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", fails);
    return fails ? 1 : 0;
}
