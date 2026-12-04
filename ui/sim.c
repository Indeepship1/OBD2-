// Simulated truck data. See sim.h.
#include "sim.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* The simulated truck is the owner's Tacoma: AC60E ratios, 3.909 axle, 2.566 low
 * range, and the ECU's speed is based on the stock 265/70R16 (30.61"). */
static const float GEARS[] = { 3.600f, 2.090f, 1.488f, 1.000f, 0.687f, 0.580f };
#define FINAL 3.909f
#define LOW   2.566f
#define STOCK_IN 30.61f

/* engine rpm for a gear at the ECU's speed, with a little converter slip */
static float rpm_for(int gear, float ecu_mph, bool low, float slip)
{
    if (gear < 1 || gear > 6 || ecu_mph < 0.5f) return 700;
    float wheel = ecu_mph * 1056.f / ((float)M_PI * STOCK_IN);
    float r = wheel * FINAL * GEARS[gear - 1] * (low ? LOW : 1.f) * (1.f + slip);
    return r < 700 ? 700 : r;
}

static sim_scenario_t scen;
static uint32_t scen_start;

static const char *NAMES[SIM_COUNT] = {
    "Highway cruise", "Towing up a grade", "Trail, 4LO", "Diesel example", "Not synced 18 days",
};

void sim_set_scenario(sim_scenario_t s, uint32_t now_ms) { scen = s; scen_start = now_ms; }
void sim_next_scenario(uint32_t now_ms) { sim_set_scenario((sim_scenario_t)((scen + 1) % SIM_COUNT), now_ms); }
const char *sim_scenario_name(void) { return NAMES[scen]; }

static float wob(float t, float period, float amp) { return amp * sinf(2.f * (float)M_PI * t / period); }
static float rise(float t, float tau) { return 1.f - expf(-t / tau); }

/* winding route in the Track page's 520x416 map tile, growing as you drive */
static lv_point_precise_t route[48];
static int route_points(float t)
{
    int n = 2 + (int)(t / 4.f);
    if (n > 48) n = 48;
    for (int i = 0; i < n; i++) {
        float u = i / 47.f;
        route[i].x = (int)(60 + u * 390 + 38 * sinf(u * 9.0f));
        route[i].y = (int)(360 - u * 250 - 55 * sinf(u * 4.2f) + 18 * cosf(u * 17.f));
    }
    return n;
}

void sim_step(ui_data_t *d, uint32_t now_ms)
{
    static char clock[8], moving[8];
    float t = (now_ms - scen_start) / 1000.f;          /* seconds into the scenario */
    uint32_t mins = 16 * 60 + 12 + now_ms / 60000;     /* clock starts at 4:12 PM */
    int h24 = (int)(mins / 60) % 24, mm = (int)(mins % 60);
    snprintf(clock, sizeof clock, "%d:%02d", h24 % 12 ? h24 % 12 : 12, mm);
    int mv = 72 + (int)(t / 60);
    snprintf(moving, sizeof moving, "%d:%02d", mv / 60, mv % 60);

    memset(d, 0, sizeof *d);
    d->vehicle_name = "2020 Toyota Tacoma";
    d->clock = clock; d->hour24 = h24;
    d->obd_link = true;
    d->gps_sats = 10 + (int)wob(t, 47, 1.6f);
    d->days_since_sync = 2;

    /* highway baseline */
    d->atf_pan_f = 176 + 4 * rise(t, 120) + wob(t, 37, 1.2f);
    d->atf_conv_f = d->atf_pan_f + 12;
    d->coolant_f = 197 + wob(t, 23, 1.5f);
    d->iat_f = 88 + wob(t, 61, 2);
    d->battery_v = 14.3f + wob(t, 13, 0.08f);
    d->load_pct = 34 + wob(t, 9, 5);
    d->throttle_pct = 18 + wob(t, 9, 3);
    d->gear = 6;
    d->dash_mph = 65 + wob(t, 29, 1.5f);
    d->elevation_ft = 5280 + wob(t, 120, 60);
    d->heading_deg = fmodf(312 + wob(t, 90, 8) + 360, 360);

    d->trip_mi = 48.2f + t * 65.f / 3600.f;
    d->moving_time = moving;
    d->max_elev_ft = 8110;
    d->route = route; d->route_len = route_points(t);

    d->egt_f = d->boost_psi = d->rail_kpsi = d->dpf_soot_pct = d->def_pct = NAN;

    d->dtc_count = 0; d->dtc_code = ""; d->dtc_desc = ""; d->dtc_note = "";
    d->stft_b1 = 1.6f + wob(t, 3, 1.2f); d->ltft_b1 = 2.3f;
    d->stft_b2 = -0.8f + wob(t, 3.4f, 1.2f); d->ltft_b2 = 1.6f;
    d->vin = "3TMCZ5AN0LM000001";   /* sample VIN: 2020 Tacoma (serial is made up) */
    d->vin_masked = "3TMCZ5AN\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2";
    d->protocol = "Simulated";
    d->supported_pids = 42;
    d->demo_text = NAMES[scen];

    switch (scen) {
    case SIM_HIGHWAY:
        break;
    case SIM_TOWING:   /* red alert after about 2.5 minutes */
        d->atf_pan_f = 182 + 76 * rise(t, 80) + wob(t, 17, 0.8f);
        d->atf_conv_f = d->atf_pan_f + 10;
        d->coolant_f = 200 + 12 * rise(t, 120) + wob(t, 19, 1);
        d->iat_f = 104 + wob(t, 41, 3);
        d->load_pct = 78 + wob(t, 7, 7);
        d->throttle_pct = 62 + wob(t, 7, 8);
        d->gear = d->load_pct > 82 ? 4 : 5;
        d->dash_mph = 55 + wob(t, 23, 2);
        d->battery_v = 14.1f + wob(t, 13, 0.06f);
        break;
    case SIM_TRAIL:
        d->low_range = true;
        d->atf_pan_f = 186 + 6 * rise(t, 200) + wob(t, 31, 1.5f);
        d->atf_conv_f = d->atf_pan_f + 14;
        d->coolant_f = 203 + wob(t, 43, 2);
        d->battery_v = 14.1f + wob(t, 11, 0.08f);
        d->load_pct = 41 + wob(t, 4, 12);
        d->dash_mph = 3.5f + wob(t, 6, 1.5f);
        d->gear = d->dash_mph > 4.5f ? 2 : 1;
        d->elevation_ft = 7240 + t * 1.6f + wob(t, 30, 6);
        d->heading_deg = fmodf(200 + t * 0.9f + wob(t, 14, 35) + 720, 360);
        d->max_elev_ft = d->elevation_ft > 8110 ? d->elevation_ft : 8110;
        d->dtc_count = 1; d->dtc_code = "P0171"; d->dtc_desc = "System too lean (Bank 1)";
        d->dtc_note = "Pending \xC2\xB7 first seen today";
        d->stft_b1 = 6.3f + wob(t, 3, 1.5f); d->ltft_b1 = 11.4f;
        d->trip_mi = 12.4f + t * 4.f / 3600.f;
        break;
    case SIM_DIESEL: {
        d->vehicle_name = "Diesel example";
        d->diesel = true;
        d->coolant_f = 192 + wob(t, 29, 1.5f);
        d->atf_pan_f = 168 + wob(t, 37, 1.5f); d->atf_conv_f = d->atf_pan_f + 10;
        d->load_pct = 55 + wob(t, 8, 15);
        d->egt_f = 980 + 140 * (0.5f + 0.5f * sinf(t / 9.f)) + wob(t, 3, 10);
        d->boost_psi = 18 + 10 * (0.5f + 0.5f * sinf(t / 9.f));
        d->rail_kpsi = 24 + 4 * (0.5f + 0.5f * sinf(t / 9.f));
        float soot = fmodf(38 + t * 0.4f, 100);         /* fills, then regens */
        d->regen_active = soot > 80;
        d->dpf_soot_pct = d->regen_active ? 80 - (soot - 80) * 4 : soot;
        if (d->dpf_soot_pct < 0) d->dpf_soot_pct = 0;
        d->def_pct = 62 - t * 0.01f;
        d->protocol = "Simulated (diesel)";
        break; }
    case SIM_NOT_SYNCED:
        d->days_since_sync = 18;
        break;
    default: break;
    }
    d->true_mph = d->dash_mph;   /* app.c corrects for the tire size */
    float slip = d->gear >= 5 ? 0.01f : 0.06f;
    d->rpm = rpm_for(d->gear, d->dash_mph, d->low_range, slip);
}
