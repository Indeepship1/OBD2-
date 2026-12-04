// obd2-sensor main firmware - steps 3-4: live display on simulated data,
// with vehicle profiles (ui/profiles.c).
//
// Runs the touch UI (ui/app.c) on the Waveshare 4.3B with data from the
// simulator (ui/sim.c). Step 5 swaps the simulator for the truck's CAN bus,
// GPS and the microSD log.
//
// Serial commands (115200 baud): n = next demo scenario, r = clear saved
// settings and reboot into vehicle setup, s = print status.
#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

#include "board.h"
extern "C" {
#include "app.h"
#include "profiles.h"
#include "sim.h"
}

static const char *FW_VERSION = "0.4.0-sim";

static constexpr int DRAW_LINES = 48;   // partial render buffers: 800 x 48 px each, internal RAM
static constexpr uint32_t DATA_MS = 100;

static Preferences prefs;
static ui_data_t data;
static uint32_t last_data, last_stat, frames;

/* ------------------------------------------------------------ LVGL port */
static uint32_t tick_ms() { return millis(); }

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    board_lcd_draw(a->x1, a->y1, a->x2, a->y2, px);
    if (lv_display_flush_is_last(d)) frames++;
    lv_display_flush_ready(d);
}

static void touch_cb(lv_indev_t *, lv_indev_data_t *d)
{
    int16_t x, y;
    bool down = board_touch_read(&x, &y);
    d->point.x = x;
    d->point.y = y;
    d->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void lvgl_start()
{
    lv_init();
    lv_tick_set_cb(tick_ms);
    lv_display_t *disp = lv_display_create(UI_W, UI_H);
    size_t bytes = UI_W * DRAW_LINES * 2;
    void *b1 = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    void *b2 = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    lv_display_set_buffers(disp, b1, b2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, flush_cb);

    lv_indev_t *touch = lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch, touch_cb);
}

/* ------------------------------------------------------------ app hooks */
static void save_str(const char *key, const char *value) { prefs.putString(key, value); }
static void save_int(const char *key, int value) { prefs.putInt(key, value); }
static void set_beeper(bool on) { board_beeper(on); }
static void next_demo() { sim_next_scenario(millis()); Serial.printf("demo: %s\n", sim_scenario_name()); }

static void print_status()
{
    int p = app_profile();
    Serial.printf("obd2-sensor %s | vehicle: %s | demo: %s | page %d | heap %u internal, %u PSRAM | touch %s\n",
                  FW_VERSION, p >= 0 ? prof_get(p)->id : "(not set)", sim_scenario_name(), (int)app_current_page(),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                  board_touch_ok() ? "ok" : "MISSING");
}

void setup()
{
    Serial.begin(115200);
    delay(300);
    Serial.printf("obd2-sensor %s\n", FW_VERSION);
    Serial.printf("PSRAM: %u bytes, flash: %u bytes\n",
                  (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFlashChipSize());

    if (!board_init()) Serial.println("board init failed: check the board model (needs the 4.3B)");

    prefs.begin("obd2", false);
    static String profile, tire_orig, tire_now;   // must outlive app_init
    profile = prefs.getString("profile", "");
    tire_orig = prefs.getString("tire_orig", "");
    tire_now = prefs.getString("tire_now", "");
    app_config_t cfg = {};
    cfg.profile = profile.length() ? profile.c_str() : nullptr;
    cfg.tire_orig = tire_orig.length() ? tire_orig.c_str() : nullptr;
    cfg.tire_now = tire_now.length() ? tire_now.c_str() : nullptr;
    cfg.night_mode = prefs.getInt("night", APP_NIGHT_AUTO);
    cfg.metric = prefs.getInt("metric", 0) != 0;

    lvgl_start();
    static const app_platform_t pf = { save_str, save_int, set_beeper, next_demo };
    sim_set_scenario(SIM_HIGHWAY, millis());
    app_init(&pf, &cfg);
    print_status();
}

void loop()
{
    uint32_t now = millis();
    if (now - last_data >= DATA_MS) {
        last_data = now;
        sim_step(&data, now);
        app_update(&data, now);
    }
    if (now - last_stat >= 10000) {
        Serial.printf("fps %.1f\n", frames / ((now - last_stat) / 1000.f));
        frames = 0;
        last_stat = now;
    }
    while (Serial.available()) {
        switch (Serial.read()) {
        case 'n': next_demo(); break;
        case 'r': prefs.clear(); Serial.println("settings cleared, rebooting"); delay(100); ESP.restart(); break;
        case 's': print_status(); break;
        default: break;
        }
    }
    uint32_t wait = lv_timer_handler();
    delay(wait > 5 ? 5 : (wait ? wait : 1));
}
