// Renders every screen of the obd2-sensor UI to PPM images using the real
// LVGL software renderer at the 4.3B's native 800x480 / RGB565.
//   make            -> out/*.png
// Sample data: 2020 Tacoma TRD Off-Road V6 on 285/70R17 tires.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "ui.h"

static uint16_t fb[UI_W * UI_H];

static void flush_cb(lv_display_t *disp, const lv_area_t *a, uint8_t *px)
{
    const uint16_t *src = (const uint16_t *)px;
    int w = lv_area_get_width(a);
    for (int y = a->y1; y <= a->y2; y++)
        memcpy(&fb[y * UI_W + a->x1], &src[(y - a->y1) * w], w * 2);
    lv_display_flush_ready(disp);
}

static void save_ppm(const char *name)
{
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
    printf("wrote %s\n", path);
}

static lv_display_t *disp;

static lv_obj_t *new_screen(bool night)
{
    ui_theme_set_night(night);
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_remove_style_all(scr);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

static void render(lv_obj_t *scr, const char *name)
{
    lv_obj_t *old = lv_screen_active();
    lv_screen_load(scr);
    if (old && old != scr) lv_obj_delete(old);
    lv_obj_invalidate(scr);
    lv_refr_now(disp);
    save_ppm(name);
}

static lv_obj_t *place_page(lv_obj_t *scr, ui_page_t p, const ui_data_t *d, int x)
{
    lv_obj_t *pg = ui_page(scr, p, d);
    lv_obj_set_pos(pg, x, UI_STATUS_H);
    return pg;
}

static void page_scene(const char *name, ui_page_t p, const ui_data_t *d)
{
    lv_obj_t *scr = new_screen(d->night);
    place_page(scr, p, d, 0);
    ui_status_bar(scr, ui_page_title(p), p, UI_PAGE_COUNT, d);
    render(scr, name);
}

/* a winding route inside the 520x416 map tile */
static lv_point_precise_t route[64];
static int make_route(void)
{
    int n = 0;
    for (int i = 0; i < 48; i++) {
        float t = i / 47.f;
        float x = 60 + t * 390 + 38 * sinf(t * 9.0f);
        float y = 360 - t * 250 - 55 * sinf(t * 4.2f) + 18 * cosf(t * 17.f);
        route[n].x = (int)x;
        route[n].y = (int)y;
        n++;
    }
    return n;
}

int main(void)
{
    lv_init();
    disp = lv_display_create(UI_W, UI_H);
    static uint16_t buf[UI_W * UI_H];
    lv_display_set_buffers(disp, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(disp, flush_cb);

    ui_data_t d = {
        .vehicle_name = "2020 Toyota Tacoma \xC2\xB7 3.5L V6", .clock = "4:12", .night = false,
        .obd_link = true, .gps_sats = 11, .days_since_sync = 2, .low_range = false,
        .atf_pan_f = 176, .atf_conv_f = 188, .coolant_f = 197, .iat_f = 88,
        .battery_v = 14.3f, .load_pct = 34, .throttle_pct = 18, .gear = 6,
        .dash_mph = 65, .true_mph = 65 * 32.71f / 30.61f,
        .elevation_ft = 7240, .heading_deg = 312,
        .trip_mi = 48.2f, .moving_time = "1:12", .max_elev_ft = 8110,
        .egt_f = 1020, .boost_psi = 24, .rail_kpsi = 26.5f, .dpf_soot_pct = 38, .def_pct = 62,
        .dtc_count = 0, .dtc_code = "P0171", .dtc_desc = "System too lean (Bank 1)",
        .dtc_note = "Pending \xC2\xB7 first seen today",
        .stft_b1 = 1.6f, .ltft_b1 = 2.3f, .stft_b2 = -0.8f, .ltft_b2 = 1.6f,
        .vin_masked = "3TMCZ5AN\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2", .protocol = "CAN 11-bit 500k", .supported_pids = 42,
    };
    d.route = route; d.route_len = make_route();
    static const char *const makes[] = { "Toyota", "Ford", "Chevy / GMC", "Ram", "Jeep", "Nissan", "Generic OBD-II" };
    d.setup_caption = "DETECTED FROM VIN"; d.setup_name = "Toyota Tacoma";
    d.setup_sub = "2020 \xC2\xB7 3.5L V6 \xC2\xB7 6-speed automatic \xC2\xB7 4x4";
    d.chips = makes; d.n_chips = 7; d.chip_sel = 0;
    d.tire_orig = "265/70R16"; d.tire_orig_in = 30.61f;
    d.tire_now = "285/70R17"; d.tire_now_in = 32.71f;

    /* 1-6: every page, highway cruise */
    page_scene("01-vitals", UI_PAGE_VITALS, &d);
    {   ui_data_t t = d;  /* towing up a grade */
        t.atf_pan_f = 214; t.atf_conv_f = 226; t.coolant_f = 203; t.load_pct = 71; t.iat_f = 104; t.gear = 4;
        page_scene("02-tow", UI_PAGE_TOW, &t); }
    {   ui_data_t t = d;  /* 4LO trail crawl at altitude */
        t.low_range = true; t.atf_pan_f = 188; t.coolant_f = 205; t.battery_v = 14.1f; t.true_mph = 4; t.gear = 1;
        page_scene("03-trail", UI_PAGE_TRAIL, &t); }
    page_scene("04-track", UI_PAGE_TRACK, &d);
    {   ui_data_t t = d;  /* diesel example */
        t.diesel = true; t.coolant_f = 192;
        page_scene("05-diesel-example", UI_PAGE_DIESEL, &t); }
    {   ui_data_t t = d;  /* check-engine light on, lean code */
        t.dtc_count = 1; t.stft_b1 = 6.3f; t.ltft_b1 = 11.4f;
        page_scene("06-diag", UI_PAGE_DIAG, &t); }

    /* 7: critical alert */
    {   ui_data_t t = d;
        t.atf_pan_f = 249; t.atf_conv_f = 258; t.gear = 6;
        lv_obj_t *scr = new_screen(false);
        place_page(scr, UI_PAGE_VITALS, &t, 0);
        ui_status_bar(scr, "VITALS", 0, UI_PAGE_COUNT, &t);
        ui_banner(scr, "TRANS 249\xC2\xB0" "F \xE2\x80\x94 SLOW DOWN \xC2\xB7 USE S4", UI_LEVEL_CRIT);
        render(scr, "07-alert-critical"); }

    /* 8: not synced for 2.5 weeks */
    {   ui_data_t t = d;
        t.days_since_sync = 18;
        lv_obj_t *scr = new_screen(false);
        place_page(scr, UI_PAGE_VITALS, &t, 0);
        ui_status_bar(scr, "VITALS", 0, UI_PAGE_COUNT, &t);
        ui_banner(scr, "Not synced in 18 days \xE2\x80\x94 park near home WiFi to upload trips", UI_LEVEL_WARN);
        render(scr, "08-not-synced"); }

    /* 9: mid-swipe, Vitals sliding out, Tow sliding in */
    {   lv_obj_t *scr = new_screen(false);
        place_page(scr, UI_PAGE_VITALS, &d, -330);
        ui_data_t t = d; t.atf_pan_f = 176; t.atf_conv_f = 188; t.load_pct = 34; t.gear = 6;
        place_page(scr, UI_PAGE_TOW, &t, UI_W - 330);
        ui_status_bar(scr, "VITALS", 0, UI_PAGE_COUNT, &d);
        render(scr, "09-swipe-in-progress"); }

    /* 10-11: night */
    {   ui_data_t t = d; t.night = true; t.clock = "9:47";
        page_scene("10-vitals-night", UI_PAGE_VITALS, &t);
        page_scene("11-track-night", UI_PAGE_TRACK, &t); }

    /* 12-13: first boot and settings */
    {   lv_obj_t *scr = new_screen(false);
        lv_obj_t *pg = ui_vehicle_setup(scr, &d);
        lv_obj_set_pos(pg, 0, UI_STATUS_H);
        ui_status_bar(scr, "VEHICLE SETUP", -1, 0, &d);
        render(scr, "12-vehicle-setup"); }
    {   lv_obj_t *scr = new_screen(false);
        lv_obj_t *pg = ui_settings(scr, &d);
        lv_obj_set_pos(pg, 0, UI_STATUS_H);
        ui_status_bar(scr, "SETTINGS", -1, 0, &d);
        render(scr, "13-settings"); }
    return 0;
}
