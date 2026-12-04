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
static int saved_make = -2, saved_night = -1;
static void save_vehicle(int m) { saved_make = m; }
static void save_night(int m) { saved_night = m; }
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

int main(void)
{
    lv_init();
    lv_tick_set_cb(tick);
    disp = lv_display_create(UI_W, UI_H);
    static uint16_t buf[UI_W * UI_H];
    lv_display_set_buffers(disp, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(disp, flush_cb);
    lv_indev_t *ind = lv_indev_create();
    lv_indev_set_type(ind, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(ind, read_cb);

    app_platform_t pf = { save_vehicle, save_night, set_beeper, next_demo };
    sim_set_scenario(SIM_HIGHWAY, 0);
    app_init(&pf, -1, APP_NIGHT_OFF);   /* first boot, day theme */
    run(500);

    printf("first boot\n");
    check(app_screen() == APP_SCREEN_SETUP, "first boot opens vehicle setup");
    shot("s3-01-first-boot-setup");
    tap(500, 316);                       /* "Ford" chip */
    run(200);
    shot("s3-02-pick-ford");
    tap(380, 316);                       /* back to "Toyota" */
    tap(658, 159);                       /* USE THIS */
    run(300);
    check(app_screen() == APP_SCREEN_DASH, "USE THIS opens the dashboard");
    check(saved_make == 0, "Toyota saved");
    shot("s3-03-vitals-live");

    printf("swipe\n");
    drag(620, 260, 180, 260, 320, "s3-04-mid-swipe");
    check(app_current_page() == UI_PAGE_TOW, "swipe left goes Vitals -> Tow");
    shot("s3-05-tow");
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
    hold(400, 26, 1300);
    check(app_screen() == APP_SCREEN_SETTINGS, "holding the status bar opens settings");
    shot("s3-06-settings");
    tap(400, 52 + 4 + 1 * 45 + 22);      /* tire row: toast */
    shot("s3-07-toast");
    tap(400, 52 + 4 + 8 * 45 + 22);      /* demo row: -> towing */
    check(strcmp(sim_scenario_name(), "Towing up a grade") == 0, "demo row switches scenario");
    tap(60, 26);                         /* back */
    check(app_screen() == APP_SCREEN_DASH, "back arrow returns to dashboard");
    drag(620, 260, 180, 260, 320, NULL); /* to Tow */

    printf("towing alert\n");
    int beeps0 = beeps;
    run(100 * 1000);
    shot("s3-08-tow-warming");
    run(80 * 1000);
    shot("s3-09-tow-critical");
    check(beeps - beeps0 >= 3, "critical alert beeps");
    drag(400, 90, 400, 260, 250, NULL);  /* swipe the banner down */
    shot("s3-10-snoozed");
    int beeps1 = beeps;
    run(30 * 1000);
    check(beeps == beeps1, "snoozed alert stays quiet");

    printf("night\n");
    hold(400, 26, 1300);
    tap(400, 52 + 4 + 5 * 45 + 22);      /* night row: Off -> Auto (4:15 PM: still day) */
    tap(400, 52 + 4 + 5 * 45 + 22);      /* Auto -> Always on */
    check(app_night_active() && saved_night == APP_NIGHT_ON, "night mode on and saved");
    shot("s3-11-settings-night");
    tap(60, 26);
    shot("s3-12-tow-night");

    printf("diesel\n");
    hold(400, 26, 1300);
    tap(400, 52 + 4 + 8 * 45 + 22);      /* -> trail */
    tap(400, 52 + 4 + 8 * 45 + 22);      /* -> diesel */
    tap(400, 52 + 4 + 5 * 45 + 22);      /* night -> Off */
    tap(60, 26);
    run(2000);
    for (int i = 0; i < 6; i++) drag(620, 260, 180, 260, 320, NULL);
    drag(150, 260, 650, 260, 320, NULL);  /* Diag -> Diesel */
    check(app_current_page() == UI_PAGE_DIESEL, "diesel profile adds the Diesel page");
    shot("s3-13-diesel-live");

    printf("not synced\n");
    hold(400, 26, 1300);
    tap(400, 52 + 4 + 8 * 45 + 22);      /* -> not synced */
    tap(60, 26);
    run(1500);
    shot("s3-14-not-synced");
    tap(400, 82);                        /* tap the notice to hide it */
    run(1000);
    shot("s3-15-notice-closed");

    printf("\n%s (%d failed)\n", fails ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", fails);
    return fails ? 1 : 0;
}
