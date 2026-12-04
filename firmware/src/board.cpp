// Waveshare ESP32-S3-Touch-LCD-4.3B drivers. See board.h.
//
// Values marked VERIFY come from Waveshare's published defaults for this
// board and are checked on the bench (step 6 checklist):
//   - panel timings: if the picture is shifted or flickers, adjust here
//   - touch orientation: if taps land mirrored, flip TOUCH_SWAP/INVERT
//   - beeper polarity on DO0
#include "board.h"

#include <Arduino.h>
#include <Wire.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_rgb.h>

namespace {

// I2C bus shared by the CH422G, GT911 touch and the RTC
constexpr int PIN_SDA = 8, PIN_SCL = 9;
constexpr int PIN_TP_INT = 4;

// RGB LCD (ST7262 panel, 800x480, 16-bit RGB565)
constexpr int PIN_HSYNC = 46, PIN_VSYNC = 3, PIN_DE = 5, PIN_PCLK = 7;
// data lines in esp_lcd order: B3..B7, G2..G7, R3..R7
constexpr int PIN_DATA[16] = { 14, 38, 18, 17, 10,       // B3 B4 B5 B6 B7
                               39, 0, 45, 48, 47, 21,    // G2 G3 G4 G5 G6 G7
                               1, 2, 42, 41, 40 };       // R3 R4 R5 R6 R7
constexpr int LCD_W = 800, LCD_H = 480;
constexpr uint32_t PCLK_HZ = 16 * 1000 * 1000;           // VERIFY
constexpr int HSYNC_PW = 4, HSYNC_BP = 8, HSYNC_FP = 8;  // VERIFY
constexpr int VSYNC_PW = 4, VSYNC_BP = 8, VSYNC_FP = 8;  // VERIFY

// CH422G: each register is its own 7-bit I2C address
constexpr uint8_t CH422G_MODE = 0x24;   // bit0 = IO0-7 as outputs
constexpr uint8_t CH422G_IO   = 0x38;   // IO0-7 output levels
constexpr uint8_t CH422G_OC   = 0x23;   // OC0-3 open-drain outputs (isolated DO0/DO1)
constexpr uint8_t EXIO_DI0 = 1 << 0, EXIO_TP_RST = 1 << 1, EXIO_BL = 1 << 2,
                  EXIO_LCD_RST = 1 << 3, EXIO_SD_CS = 1 << 4, EXIO_DI1 = 1 << 5;
constexpr uint8_t OC_DO0 = 1 << 0;
constexpr bool BEEP_ACTIVE_LOW = true;  // VERIFY: DO0 conducts when OC0 is pulled low

// GT911 touch
constexpr uint8_t GT911_ADDRS[2] = { 0x5D, 0x14 };
constexpr bool TOUCH_SWAP_XY = false, TOUCH_INVERT_X = false, TOUCH_INVERT_Y = false;  // VERIFY

uint8_t exio = EXIO_DI0 | EXIO_DI1 | EXIO_SD_CS;   // resets held low, backlight off
uint8_t oc = 0x0F;                                   // all open-drain outputs released
esp_lcd_panel_handle_t panel = nullptr;
uint8_t gt_addr = 0;
int16_t last_x, last_y;
bool last_down;

bool write1(uint8_t addr, uint8_t v)
{
    Wire.beginTransmission(addr);
    Wire.write(v);
    return Wire.endTransmission() == 0;
}

bool exio_write() { return write1(CH422G_IO, exio); }

bool gt_read(uint16_t reg, uint8_t *buf, size_t n)
{
    Wire.beginTransmission(gt_addr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)gt_addr, (int)n) != (int)n) return false;
    for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
    return true;
}

bool gt_write1(uint16_t reg, uint8_t v)
{
    Wire.beginTransmission(gt_addr);
    Wire.write(reg >> 8);
    Wire.write(reg & 0xFF);
    Wire.write(v);
    return Wire.endTransmission() == 0;
}

// Reset the GT911 with INT held low so it takes address 0x5D.
void touch_reset()
{
    pinMode(PIN_TP_INT, OUTPUT);
    digitalWrite(PIN_TP_INT, LOW);
    exio &= ~EXIO_TP_RST; exio_write();
    delay(10);
    exio |= EXIO_TP_RST; exio_write();
    delay(10);
    pinMode(PIN_TP_INT, INPUT);
    delay(60);
}

bool touch_detect()
{
    for (uint8_t a : GT911_ADDRS) {
        gt_addr = a;
        uint8_t id[4];
        if (gt_read(0x8140, id, 4)) {   // product id, e.g. "911"
            Serial.printf("touch: GT%c%c%c%c at 0x%02X\n", id[0], id[1], id[2], id[3] ? id[3] : ' ', a);
            return true;
        }
    }
    gt_addr = 0;
    return false;
}

bool panel_init()
{
    esp_lcd_rgb_panel_config_t cfg = {};
    cfg.clk_src = LCD_CLK_SRC_PLL160M;
    cfg.timings.pclk_hz = PCLK_HZ;
    cfg.timings.h_res = LCD_W;
    cfg.timings.v_res = LCD_H;
    cfg.timings.hsync_pulse_width = HSYNC_PW;
    cfg.timings.hsync_back_porch = HSYNC_BP;
    cfg.timings.hsync_front_porch = HSYNC_FP;
    cfg.timings.vsync_pulse_width = VSYNC_PW;
    cfg.timings.vsync_back_porch = VSYNC_BP;
    cfg.timings.vsync_front_porch = VSYNC_FP;
    cfg.timings.flags.pclk_active_neg = 1;
    cfg.data_width = 16;
    cfg.psram_trans_align = 64;
    cfg.hsync_gpio_num = PIN_HSYNC;
    cfg.vsync_gpio_num = PIN_VSYNC;
    cfg.de_gpio_num = PIN_DE;
    cfg.pclk_gpio_num = PIN_PCLK;
    for (int i = 0; i < 16; i++) cfg.data_gpio_nums[i] = PIN_DATA[i];
    cfg.disp_gpio_num = -1;
    cfg.flags.fb_in_psram = 1;
    if (esp_lcd_new_rgb_panel(&cfg, &panel) != ESP_OK) return false;
    esp_lcd_panel_reset(panel);
    esp_lcd_panel_init(panel);
    return true;
}

}  // namespace

bool board_init()
{
    Wire.begin(PIN_SDA, PIN_SCL, 400000);
    if (!write1(CH422G_MODE, 0x01)) {
        Serial.println("board: CH422G IO expander not responding");
        return false;
    }
    exio_write();
    write1(CH422G_OC, oc);

    touch_reset();
    if (!touch_detect()) Serial.println("touch: GT911 not found");

    exio |= EXIO_LCD_RST; exio_write();
    delay(20);
    if (!panel_init()) {
        Serial.println("board: RGB panel init failed");
        return false;
    }
    board_backlight(true);
    return true;
}

void board_lcd_draw(int x1, int y1, int x2, int y2, const void *pixels)
{
    esp_lcd_panel_draw_bitmap(panel, x1, y1, x2 + 1, y2 + 1, pixels);
}

bool board_touch_ok() { return gt_addr != 0; }

bool board_touch_read(int16_t *x, int16_t *y)
{
    if (gt_addr) {
        uint8_t st;
        if (gt_read(0x814E, &st, 1) && (st & 0x80)) {   // bit7: new data ready
            int n = st & 0x0F;
            uint8_t p[4];
            if (n > 0 && n <= 5 && gt_read(0x8150, p, 4)) {
                int16_t tx = p[0] | (p[1] << 8), ty = p[2] | (p[3] << 8);
                if (TOUCH_SWAP_XY) { int16_t t = tx; tx = ty; ty = t; }
                if (TOUCH_INVERT_X) tx = LCD_W - 1 - tx;
                if (TOUCH_INVERT_Y) ty = LCD_H - 1 - ty;
                last_x = tx; last_y = ty; last_down = true;
            } else {
                last_down = false;
            }
            gt_write1(0x814E, 0);   // ack
        }
    }
    *x = last_x; *y = last_y;
    return last_down;
}

void board_backlight(bool on)
{
    if (on) exio |= EXIO_BL; else exio &= ~EXIO_BL;
    exio_write();
}

void board_beeper(bool on)
{
    bool low = on == BEEP_ACTIVE_LOW;
    if (low) oc &= ~OC_DO0; else oc |= OC_DO0;
    write1(CH422G_OC, oc);
}
