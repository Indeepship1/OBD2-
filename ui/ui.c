// obd2-sensor UI: theme, widget helpers and page layouts. See ui.h.
//
// Display rules (from docs/plan.md):
//  - grey/white when normal; amber = keep an eye on it; red = act now
//  - only show what the factory cluster doesn't (no speedo/tach/fuel/MPG)
//  - few, large numbers per page; labels small and dim
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(font_label);
LV_FONT_DECLARE(font_small);
LV_FONT_DECLARE(font_mid);
LV_FONT_DECLARE(font_value);
LV_FONT_DECLARE(font_big);

/* ------------------------------------------------------------------ theme */
typedef struct {
    lv_color_t bg, tile, line, text, dim, value, warn, crit, ok, on_banner;
} palette_t;

static palette_t P;

void ui_theme_set_night(bool night)
{
    if (!night) {
        P.bg = lv_color_hex(0x000000);   P.tile = lv_color_hex(0x0d0f12);
        P.line = lv_color_hex(0x232830); P.text = lv_color_hex(0xe9edf2);
        P.dim = lv_color_hex(0x7d8794);  P.value = lv_color_hex(0xeef1f4);
        P.warn = lv_color_hex(0xf0a020); P.crit = lv_color_hex(0xff3b30);
        P.ok = lv_color_hex(0x3fb950);   P.on_banner = lv_color_hex(0x111111);
    } else {   /* warm, dim, no pure white: easy on night vision */
        P.bg = lv_color_hex(0x000000);   P.tile = lv_color_hex(0x070707);
        P.line = lv_color_hex(0x161514); P.text = lv_color_hex(0xb8a78f);
        P.dim = lv_color_hex(0x5f5447);  P.value = lv_color_hex(0xc9b48f);
        P.warn = lv_color_hex(0xc98612); P.crit = lv_color_hex(0xd92b22);
        P.ok = lv_color_hex(0x5a8f4e);   P.on_banner = lv_color_hex(0x0a0a0a);
    }
}

/* defaults until a vehicle profile sets its own (2020 Tacoma) */
static ui_limits_t LIM = { 220, 245, 230, 255, 220, 230, 1150, 1250 };
void ui_set_limits(const ui_limits_t *l) { if (l) LIM = *l; }

static ui_level_t level2(float v, float warn, float crit)
{
    if (isnan(v)) return UI_LEVEL_OK;
    if (crit > 0 && v >= crit) return UI_LEVEL_CRIT;
    if (warn > 0 && v >= warn) return UI_LEVEL_WARN;
    return UI_LEVEL_OK;
}
ui_level_t ui_level_atf(float f)     { return level2(f, LIM.atf_warn, LIM.atf_crit); }
ui_level_t ui_level_conv(float f)    { return level2(f, LIM.conv_warn, LIM.conv_crit); }
ui_level_t ui_level_coolant(float f) { return level2(f, LIM.cool_warn, LIM.cool_crit); }
ui_level_t ui_level_egt(float f)     { return level2(f, LIM.egt_warn, LIM.egt_crit); }
ui_level_t ui_level_battery(float v) { return v <= 11.8f ? UI_LEVEL_CRIT : (v <= 12.2f || v >= 15.0f) ? UI_LEVEL_WARN : UI_LEVEL_OK; }

/* ------------------------------------------------------------------ units */
static bool M;   /* metric, set by each builder from its data */
float       ui_temp(float f, bool metric)  { return metric && !isnan(f) ? (f - 32.f) * 5.f / 9.f : f; }
const char *ui_temp_unit(bool metric)      { return metric ? "\xC2\xB0" "C" : "\xC2\xB0" "F"; }
#define UT       ui_temp_unit(M)
#define T(f)     ui_temp((f), M)
#define SPD(v)   (M ? (v) * 1.609344f : (v))
#define US       (M ? "km/h" : "mph")
#define DIST(v)  (M ? (v) * 1.609344f : (v))
#define UD       (M ? "km" : "mi")
#define ELEV(v)  (M ? (v) * 0.3048f : (v))
#define UE       (M ? "m" : "ft")

static lv_color_t level_color(ui_level_t l) { return l == UI_LEVEL_CRIT ? P.crit : l == UI_LEVEL_WARN ? P.warn : P.value; }

/* ------------------------------------------------------------------ helpers */
static lv_obj_t *plain(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *o = plain(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, P.tile, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(o, P.line, 0);
    lv_obj_set_style_border_width(o, 2, 0);
    lv_obj_set_style_radius(o, 14, 0);
    return o;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *f, lv_color_t c, const char *s)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, s);
    return l;
}

static lv_obj_t *caption(lv_obj_t *parent, const char *s)
{
    lv_obj_t *l = text(parent, &font_label, P.dim, s);
    lv_obj_set_style_text_letter_space(l, 2, 0);
    lv_obj_set_pos(l, 18, 14);
    return l;
}

/* value + smaller unit, bottom-left aligned in the tile */
static lv_obj_t *value_unit(lv_obj_t *tile, const lv_font_t *vf, const lv_font_t *uf,
                            lv_color_t c, const char *v, const char *unit, int bottom_pad)
{
    lv_obj_t *val = text(tile, vf, c, v);
    lv_obj_align(val, LV_ALIGN_BOTTOM_LEFT, 16, -bottom_pad);
    if (unit && *unit) {
        lv_obj_t *u = text(tile, uf, P.dim, unit);
        lv_obj_align_to(u, val, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -(int)(lv_font_get_line_height(vf) * 0.12f));
    }
    return val;
}

static void apply_level(lv_obj_t *tile, ui_level_t l)
{
    if (l == UI_LEVEL_WARN) lv_obj_set_style_border_color(tile, P.warn, 0);
    if (l == UI_LEVEL_CRIT) {
        lv_obj_set_style_border_color(tile, P.crit, 0);
        lv_obj_set_style_bg_color(tile, lv_color_mix(P.crit, P.tile, 40), 0);
    }
}

typedef enum { T_BIG, T_MED, T_SMALL } tile_size_t;

static lv_obj_t *tile(lv_obj_t *parent, int x, int y, int w, int h, const char *label,
                      const char *v, const char *unit, tile_size_t sz, ui_level_t l)
{
    lv_obj_t *t = box(parent, x, y, w, h);
    caption(t, label);
    const lv_font_t *vf = sz == T_BIG ? &font_big : sz == T_MED ? &font_value : &font_small;
    const lv_font_t *uf = sz == T_SMALL ? &font_label : &font_mid;
    value_unit(t, vf, uf, level_color(l), v, unit, sz == T_BIG ? 6 : sz == T_SMALL ? 22 : 10);
    apply_level(t, l);
    return t;
}

static lv_obj_t *foot(lv_obj_t *tile, const char *s)
{
    lv_obj_t *l = text(tile, &font_label, P.dim, s);
    lv_obj_align(l, LV_ALIGN_TOP_RIGHT, -16, 15);
    return l;
}

static void fmt_f(char *buf, size_t n, float v, int decimals)
{
    if (isnan(v)) { snprintf(buf, n, "--"); return; }
    if (decimals == 0 && fabsf(v) >= 1000) {
        int iv = (int)lroundf(v);
        snprintf(buf, n, "%d,%03d", iv / 1000, abs(iv % 1000));
    } else {
        snprintf(buf, n, "%.*f", decimals, (double)v);
    }
}

static void sparkline(lv_obj_t *parent, int x, int y, int w, int h, const int16_t *vals, int n,
                      int lo, int hi, int warn_at)
{
    lv_obj_t *c = lv_chart_create(parent);
    lv_obj_remove_style_all(c);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_size(c, w, h);
    lv_chart_set_type(c, LV_CHART_TYPE_LINE);
    lv_chart_set_div_line_count(c, 0, 0);
    lv_chart_set_point_count(c, n);
    lv_chart_set_range(c, LV_CHART_AXIS_PRIMARY_Y, lo, hi);
    lv_obj_set_style_line_width(c, 3, LV_PART_ITEMS);
    lv_obj_set_style_width(c, 0, LV_PART_INDICATOR);
    lv_obj_set_style_height(c, 0, LV_PART_INDICATOR);
    lv_chart_series_t *s = lv_chart_add_series(c, P.dim, LV_CHART_AXIS_PRIMARY_Y);
    for (int i = 0; i < n; i++) lv_chart_set_value_by_id(c, s, i, vals[i]);
    lv_chart_refresh(c);

    if (warn_at > lo && warn_at < hi) {   /* dashed warning line */
        static lv_point_precise_t pts[16][2];
        static int used;
        lv_point_precise_t *p = pts[used++ % 16];
        int yy = y + h - (warn_at - lo) * h / (hi - lo);
        p[0].x = x; p[0].y = yy; p[1].x = x + w; p[1].y = yy;
        lv_obj_t *ln = lv_line_create(parent);
        lv_line_set_points(ln, p, 2);
        lv_obj_set_style_line_color(ln, P.warn, 0);
        lv_obj_set_style_line_opa(ln, LV_OPA_60, 0);
        lv_obj_set_style_line_width(ln, 2, 0);
        lv_obj_set_style_line_dash_width(ln, 6, 0);
        lv_obj_set_style_line_dash_gap(ln, 6, 0);
    }
}

static void hbar(lv_obj_t *parent, int x, int y, int w, int pct, lv_color_t c)
{
    lv_obj_t *bg = plain(parent);
    lv_obj_set_pos(bg, x, y);
    lv_obj_set_size(bg, w, 12);
    lv_obj_set_style_bg_color(bg, P.line, 0);
    lv_obj_set_style_bg_opa(bg, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bg, 6, 0);
    lv_obj_t *fg = plain(bg);
    lv_obj_set_size(fg, w * pct / 100, 12);
    lv_obj_set_style_bg_color(fg, c, 0);
    lv_obj_set_style_bg_opa(fg, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(fg, 6, 0);
}

/* ------------------------------------------------------------------ touch actions */
static ui_action_cb_t action_cb;
void ui_set_action_cb(ui_action_cb_t cb) { action_cb = cb; }

static void tap_event(lv_event_t *e)
{
    uintptr_t v = (uintptr_t)lv_event_get_user_data(e);
    if (action_cb) action_cb((ui_action_t)(v >> 8), (int)(v & 0xFF));
}

/* make obj report `act` when tapped */
static void on_tap(lv_obj_t *obj, ui_action_t act, int arg)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj, tap_event, LV_EVENT_CLICKED, (void *)(((uintptr_t)act << 8) | (arg & 0xFF)));
}

void ui_make_unclickable(lv_obj_t *obj)
{
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) ui_make_unclickable(lv_obj_get_child(obj, i));
}

static lv_obj_t *page_root(lv_obj_t *parent)
{
    lv_obj_t *pg = plain(parent);
    lv_obj_set_size(pg, UI_W, UI_H - UI_STATUS_H);
    lv_obj_set_style_bg_color(pg, P.bg, 0);
    lv_obj_set_style_bg_opa(pg, LV_OPA_COVER, 0);
    return pg;
}

/* ------------------------------------------------------------------ status bar */
const char *ui_page_title(ui_page_t p)
{
    static const char *t[] = { "VITALS", "TOW", "TRAIL", "TRACK", "DIESEL", "DIAGNOSTICS" };
    return p < UI_PAGE_COUNT ? t[p] : "";
}

lv_obj_t *ui_status_bar(lv_obj_t *parent, const char *title, int idx, int count, const ui_data_t *d)
{
    return ui_status_bar_ex(parent, title, idx, count, d, false);
}

lv_obj_t *ui_status_bar_ex(lv_obj_t *parent, const char *title, int idx, int count,
                           const ui_data_t *d, bool back_arrow)
{
    lv_obj_t *bar = plain(parent);
    lv_obj_set_size(bar, UI_W, UI_STATUS_H);
    lv_obj_set_style_bg_color(bar, P.bg, 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);

    lv_obj_t *t = text(bar, &font_small, P.text, title);
    lv_obj_set_style_text_letter_space(t, 3, 0);
    lv_obj_align(t, LV_ALIGN_LEFT_MID, 16, 0);
    if (back_arrow) {   /* big touch target over the left of the bar */
        lv_obj_t *hit = plain(bar);
        lv_obj_set_size(hit, 300, UI_STATUS_H);
        on_tap(hit, UI_ACT_BACK, 0);
        lv_obj_t *a = text(bar, &lv_font_montserrat_22, P.text, LV_SYMBOL_LEFT);
        lv_obj_align(a, LV_ALIGN_LEFT_MID, 16, 0);
        lv_obj_align(t, LV_ALIGN_LEFT_MID, 50, 0);
    }

    if (count > 0) {   /* page dots */
        lv_obj_t *dots = plain(bar);
        lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(dots, 9, 0);
        lv_obj_set_size(dots, LV_SIZE_CONTENT, 10);
        for (int i = 0; i < count; i++) {
            lv_obj_t *dot = plain(dots);
            lv_obj_set_size(dot, 10, 10);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(dot, i == idx ? P.text : P.line, 0);
            lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        }
        lv_obj_align_to(dots, t, LV_ALIGN_OUT_RIGHT_MID, 18, 0);
    }

    /* right cluster: [CHECK ENGINE n] [4LO] [sync] [gps] [OBD] [clock] */
    lv_obj_t *r = plain(bar);
    lv_obj_set_size(r, 500, UI_STATUS_H);   /* fixed width; items pack to the right edge */
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 16, 0);

    if (d->dtc_count > 0) {
        lv_obj_t *b = plain(r);
        lv_obj_set_size(b, LV_SIZE_CONTENT, 32);
        lv_obj_set_style_bg_color(b, P.warn, 0);
        lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b, 6, 0);
        lv_obj_set_style_pad_hor(b, 10, 0);
        char s[32]; snprintf(s, sizeof s, "CHECK ENGINE %d", d->dtc_count);
        lv_obj_t *l = text(b, &font_label, P.on_banner, s);
        lv_obj_center(l);
    }
    if (d->low_range) {
        lv_obj_t *l = text(r, &font_small, P.warn, "4LO");
        (void)l;
    }
    /* sync: amber once it's been 2.5 weeks (17.5 days) without a sync */
    lv_obj_t *sync = text(r, &lv_font_montserrat_22, d->days_since_sync >= 18 ? P.warn : P.dim, LV_SYMBOL_UPLOAD);
    (void)sync;
    char g[16]; snprintf(g, sizeof g, LV_SYMBOL_GPS " %d", d->gps_sats);
    lv_obj_t *gps = text(r, &lv_font_montserrat_20, d->gps_sats >= 4 ? P.dim : P.warn, g);
    (void)gps;
    text(r, &font_small, d->obd_link ? P.ok : P.crit, d->obd_link ? "OBD" : "NO LINK");
    text(r, &font_small, P.text, d->clock);
    lv_obj_align(r, LV_ALIGN_RIGHT_MID, -16, 0);
    return bar;
}

/* ------------------------------------------------------------------ pages */
static void page_vitals(lv_obj_t *pg, const ui_data_t *d)
{
    char b[32];
    fmt_f(b, sizeof b, T(d->atf_pan_f), 0);
    tile(pg, 12, 0, 382, 262, "TRANS FLUID", b, UT, T_BIG, ui_level_atf(d->atf_pan_f));
    fmt_f(b, sizeof b, T(d->coolant_f), 0);
    tile(pg, 406, 0, 382, 262, "COOLANT", b, UT, T_BIG, ui_level_coolant(d->coolant_f));

    fmt_f(b, sizeof b, d->battery_v, 1);
    tile(pg, 12, 274, 250, 142, "BATTERY", b, "V", T_MED, ui_level_battery(d->battery_v));
    if (d->gear) snprintf(b, sizeof b, "%d", d->gear);
    else snprintf(b, sizeof b, "\xE2\x80\x94");   /* em dash: converter slipping / unknown */
    tile(pg, 275, 274, 250, 142, "GEAR", b, "", T_MED, UI_LEVEL_OK);
    fmt_f(b, sizeof b, SPD(d->true_mph), 0);
    lv_obj_t *sp = tile(pg, 538, 274, 250, 142, "TRUE SPEED", b, US, T_MED, UI_LEVEL_OK);
    char f[32]; snprintf(f, sizeof f, "dash %d", (int)lroundf(SPD(d->dash_mph)));
    lv_obj_t *fl = text(sp, &font_label, P.dim, f);   /* under the caption: room for 3 digits */
    lv_obj_set_pos(fl, 18, 40);
}

static void page_tow(lv_obj_t *pg, const ui_data_t *d)
{
    static const int16_t atf[]  = {168,170,173,177,181,186,190,194,197,200,203,205,207,209,210,211,212,213,213,214};
    static const int16_t conv[] = {176,179,183,188,193,198,203,207,210,213,216,218,220,221,222,223,224,225,225,226};
    static const int16_t cool[] = {196,196,197,197,198,198,199,199,200,200,201,201,202,202,202,203,203,203,203,203};
    char b[32];
    bool live = d->hist_atf && d->hist_conv && d->hist_cool;
    int n = live ? d->hist_len : 20;
    struct { const char *lbl; float v; const int16_t *h; int warn; ui_level_t l; } t[3] = {
        { "ATF PAN",       d->atf_pan_f,  live ? d->hist_atf : atf,   (int)LIM.atf_warn, ui_level_atf(d->atf_pan_f) },
        { "ATF CONVERTER", d->atf_conv_f, live ? d->hist_conv : conv, (int)LIM.conv_warn, ui_level_conv(d->atf_conv_f) },
        { "COOLANT",       d->coolant_f,  live ? d->hist_cool : cool, (int)LIM.cool_warn, ui_level_coolant(d->coolant_f) },
    };
    for (int i = 0; i < 3; i++) {
        int x = 12 + i * 263;
        lv_obj_t *tl = box(pg, x, 0, 250, 290);
        caption(tl, t[i].lbl);
        fmt_f(b, sizeof b, T(t[i].v), 0);
        lv_obj_t *v = text(tl, &font_value, level_color(t[i].l), b);
        lv_obj_set_pos(v, 16, 40);
        lv_obj_t *u = text(tl, &font_mid, P.dim, UT);
        lv_obj_align_to(u, v, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, -8);
        if (n >= 2) sparkline(tl, 16, 140, 214, 110, t[i].h, n, 150, 260, t[i].warn);
        lv_obj_t *span = text(tl, &font_label, P.dim, "last 10 min");
        lv_obj_align(span, LV_ALIGN_BOTTOM_RIGHT, -16, -12);
        apply_level(tl, t[i].l);
    }
    fmt_f(b, sizeof b, d->load_pct, 0);
    tile(pg, 12, 302, 250, 114, "ENGINE LOAD", b, "%", T_MED, d->load_pct >= 90 ? UI_LEVEL_WARN : UI_LEVEL_OK);
    fmt_f(b, sizeof b, T(d->iat_f), 0);
    tile(pg, 275, 302, 250, 114, "INTAKE AIR", b, UT, T_MED, d->iat_f >= 140 ? UI_LEVEL_WARN : UI_LEVEL_OK);
    snprintf(b, sizeof b, "%d", d->gear);
    tile(pg, 538, 302, 250, 114, "GEAR", d->gear ? b : "\xE2\x80\x94", "", T_MED, UI_LEVEL_OK);
}

static const char *compass_word(float deg)
{
    static const char *w[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    return w[(int)lroundf(fmodf(deg + 360.f, 360.f) / 45.f) % 8];
}

static void page_trail(lv_obj_t *pg, const ui_data_t *d)
{
    char b[32];
    fmt_f(b, sizeof b, ELEV(d->elevation_ft), 0);
    lv_obj_t *el = tile(pg, 12, 0, 382, 262, M ? "ELEVATION \xC2\xB7 M" : "ELEVATION \xC2\xB7 FT", b, "", T_BIG, UI_LEVEL_OK);
    foot(el, "GPS");

    /* heading: word + degrees + compass ring with needle */
    lv_obj_t *hd = box(pg, 406, 0, 382, 262);
    caption(hd, "HEADING");
    lv_obj_t *w = text(hd, &font_value, P.value, compass_word(d->heading_deg));
    lv_obj_set_pos(w, 16, 92);
    snprintf(b, sizeof b, "%d\xC2\xB0", (int)lroundf(d->heading_deg));
    lv_obj_t *dg = text(hd, &font_mid, P.dim, b);
    lv_obj_align_to(dg, w, LV_ALIGN_OUT_BOTTOM_LEFT, 2, 4);

    const int cx = 270, cy = 140, r = 76;
    lv_obj_t *ring = plain(hd);
    lv_obj_set_pos(ring, cx - r, cy - r);
    lv_obj_set_size(ring, r * 2, r * 2);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(ring, 4, 0);
    lv_obj_set_style_border_color(ring, P.line, 0);
    lv_obj_t *n = text(hd, &font_label, P.text, "N");
    lv_obj_set_pos(n, cx - 6, cy - r + 8);
    static lv_point_precise_t needle[2];
    float a = (d->heading_deg - 90.f) * (float)M_PI / 180.f;
    needle[0].x = cx; needle[0].y = cy;
    needle[1].x = cx + (int)(cosf(a) * (r - 14));
    needle[1].y = cy + (int)(sinf(a) * (r - 14));
    lv_obj_t *ln = lv_line_create(hd);
    lv_line_set_points(ln, needle, 2);
    lv_obj_set_style_line_width(ln, 6, 0);
    lv_obj_set_style_line_rounded(ln, true, 0);
    lv_obj_set_style_line_color(ln, P.value, 0);
    lv_obj_t *hub = plain(hd);
    lv_obj_set_size(hub, 14, 14);
    lv_obj_set_pos(hub, cx - 7, cy - 7);
    lv_obj_set_style_radius(hub, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(hub, P.value, 0);
    lv_obj_set_style_bg_opa(hub, LV_OPA_COVER, 0);

    const int w4 = 185;
    fmt_f(b, sizeof b, T(d->atf_pan_f), 0);
    tile(pg, 12, 274, w4, 142, "TRANS", b, UT, T_MED, ui_level_atf(d->atf_pan_f));
    fmt_f(b, sizeof b, T(d->coolant_f), 0);
    tile(pg, 12 + (w4 + 12), 274, w4, 142, "COOLANT", b, UT, T_MED, ui_level_coolant(d->coolant_f));
    fmt_f(b, sizeof b, d->battery_v, 1);
    tile(pg, 12 + 2 * (w4 + 12), 274, w4, 142, "BATTERY", b, "V", T_MED, ui_level_battery(d->battery_v));
    fmt_f(b, sizeof b, SPD(d->true_mph), 0);
    tile(pg, 12 + 3 * (w4 + 12), 274, w4 + 1, 142, "SPEED", b, US, T_MED, UI_LEVEL_OK);
}

static void page_track(lv_obj_t *pg, const ui_data_t *d)
{
    char b[32];
    lv_obj_t *map = box(pg, 12, 0, 520, 416);
    caption(map, "TODAY'S ROUTE");
    if (d->route && d->route_len > 1) {
        lv_obj_t *ln = lv_line_create(map);
        lv_line_set_points(ln, d->route, d->route_len);
        lv_obj_set_style_line_width(ln, 5, 0);
        lv_obj_set_style_line_rounded(ln, true, 0);
        lv_obj_set_style_line_color(ln, P.dim, 0);
        /* start (hollow) and current position (solid with halo) */
        lv_obj_t *s = plain(map);
        lv_obj_set_size(s, 18, 18);
        lv_obj_set_pos(s, (int)d->route[0].x - 9, (int)d->route[0].y - 9);
        lv_obj_set_style_radius(s, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(s, 4, 0);
        lv_obj_set_style_border_color(s, P.dim, 0);
        lv_obj_set_style_bg_color(s, P.tile, 0);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
        const lv_point_precise_t *e = &d->route[d->route_len - 1];
        lv_obj_t *halo = plain(map);
        lv_obj_set_size(halo, 34, 34);
        lv_obj_set_pos(halo, (int)e->x - 17, (int)e->y - 17);
        lv_obj_set_style_radius(halo, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(halo, P.value, 0);
        lv_obj_set_style_bg_opa(halo, LV_OPA_20, 0);
        lv_obj_t *cur = plain(map);
        lv_obj_set_size(cur, 16, 16);
        lv_obj_set_pos(cur, (int)e->x - 8, (int)e->y - 8);
        lv_obj_set_style_radius(cur, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(cur, P.value, 0);
        lv_obj_set_style_bg_opa(cur, LV_OPA_COVER, 0);
    }
    lv_obj_t *nl = text(map, &font_label, P.dim, "N \xE2\x86\x91");
    lv_obj_align(nl, LV_ALIGN_TOP_RIGHT, -16, 14);
    /* scale bar */
    lv_obj_t *sb = plain(map);
    lv_obj_set_size(sb, 80, 4);
    lv_obj_align(sb, LV_ALIGN_BOTTOM_RIGHT, -16, -20);
    lv_obj_set_style_bg_color(sb, P.dim, 0);
    lv_obj_set_style_bg_opa(sb, LV_OPA_COVER, 0);
    lv_obj_t *sl = text(map, &font_label, P.dim, M ? "3 km" : "2 mi");
    lv_obj_align_to(sl, sb, LV_ALIGN_OUT_TOP_MID, 0, -4);

    fmt_f(b, sizeof b, DIST(d->trip_mi), 1);
    tile(pg, 544, 0, 244, 130, "DISTANCE", b, UD, T_MED, UI_LEVEL_OK);
    tile(pg, 544, 142, 244, 130, "MOVING TIME", d->moving_time, "", T_MED, UI_LEVEL_OK);
    fmt_f(b, sizeof b, ELEV(d->max_elev_ft), 0);
    tile(pg, 544, 284, 244, 132, "HIGHEST", b, UE, T_MED, UI_LEVEL_OK);
}

static void page_diesel(lv_obj_t *pg, const ui_data_t *d)
{
    char b[32];
    fmt_f(b, sizeof b, T(d->egt_f), 0);
    tile(pg, 12, 0, 250, 230, "EXHAUST TEMP", b, UT, T_MED, ui_level_egt(d->egt_f));
    fmt_f(b, sizeof b, M ? d->boost_psi * 0.0689476f : d->boost_psi, M ? 2 : 0);
    tile(pg, 275, 0, 250, 230, "BOOST", b, M ? "bar" : "psi", T_MED, UI_LEVEL_OK);
    fmt_f(b, sizeof b, M ? d->rail_kpsi * 6.894757f : d->rail_kpsi, M ? 0 : 1);
    tile(pg, 538, 0, 250, 230, "FUEL RAIL", b, M ? "MPa" : "k psi", T_MED, UI_LEVEL_OK);

    lv_obj_t *dpf = tile(pg, 12, 242, 250, 174, "DPF SOOT", (fmt_f(b, sizeof b, d->dpf_soot_pct, 0), b), "%", T_MED, d->dpf_soot_pct >= 85 ? UI_LEVEL_WARN : UI_LEVEL_OK);
    hbar(dpf, 16, 52, 218, (int)d->dpf_soot_pct, P.dim);
    foot(dpf, d->regen_active ? "REGEN ACTIVE" : "no regen");
    lv_obj_t *def = tile(pg, 275, 242, 250, 174, "DEF LEVEL", (fmt_f(b, sizeof b, d->def_pct, 0), b), "%", T_MED, d->def_pct <= 10 ? UI_LEVEL_WARN : UI_LEVEL_OK);
    hbar(def, 16, 52, 218, (int)d->def_pct, P.dim);
    fmt_f(b, sizeof b, T(d->coolant_f), 0);
    tile(pg, 538, 242, 250, 174, "COOLANT", b, UT, T_MED, ui_level_coolant(d->coolant_f));
}

static lv_obj_t *trim_cell(lv_obj_t *parent, float v, int x, int y, bool is_long)
{
    char b[16];
    snprintf(b, sizeof b, "%+.1f", (double)v);
    bool flag = is_long && fabsf(v) > 10.f;
    lv_obj_t *l = text(parent, &font_mid, flag ? P.warn : P.value, b);
    lv_obj_set_pos(l, x, y);
    return l;
}

static void page_diag(lv_obj_t *pg, const ui_data_t *d)
{
    lv_obj_t *codes = box(pg, 12, 0, 470, 290);
    caption(codes, "TROUBLE CODES");
    if (d->dtc_count > 0) {
        lv_obj_t *c = text(codes, &font_value, P.warn, d->dtc_code);
        lv_obj_set_pos(c, 16, 48);
        lv_obj_t *ds = text(codes, &font_small, P.text, d->dtc_desc);
        lv_obj_set_pos(ds, 18, 128);
        lv_obj_t *nt = text(codes, &font_label, P.dim, d->dtc_note);
        lv_obj_set_pos(nt, 18, 162);
    } else {
        lv_obj_t *ok = text(codes, &font_mid, P.ok, "No codes stored");
        lv_obj_set_pos(ok, 16, 52);
    }

    lv_obj_t *tr = box(pg, 494, 0, 294, 290);
    caption(tr, "FUEL TRIMS %");
    lv_obj_t *h1 = text(tr, &font_label, P.dim, "SHORT");
    lv_obj_set_pos(h1, 112, 56);
    lv_obj_t *h2 = text(tr, &font_label, P.dim, "LONG");
    lv_obj_set_pos(h2, 206, 56);
    lv_obj_t *b1 = text(tr, &font_label, P.dim, "BANK 1");
    lv_obj_set_pos(b1, 18, 96);
    trim_cell(tr, d->stft_b1, 104, 86, false);
    trim_cell(tr, d->ltft_b1, 196, 86, true);
    if (!isnan(d->stft_b2)) {
        lv_obj_t *b2 = text(tr, &font_label, P.dim, "BANK 2");
        lv_obj_set_pos(b2, 18, 146);
        trim_cell(tr, d->stft_b2, 104, 136, false);
        trim_cell(tr, d->ltft_b2, 196, 136, true);
    }
    lv_obj_t *hint = text(tr, &font_label, P.dim, "Long-term beyond \xC2\xB1" "10%:\ncheck for vacuum leak, MAF");
    lv_obj_set_pos(hint, 18, 206);

    tile(pg, 12, 302, 250, 114, "VIN", d->vin_masked, "", T_SMALL, UI_LEVEL_OK);
    tile(pg, 275, 302, 250, 114, "PROTOCOL", d->protocol, "", T_SMALL, UI_LEVEL_OK);
    char b[16]; snprintf(b, sizeof b, "%d", d->supported_pids);
    tile(pg, 538, 302, 250, 114, "SUPPORTED PIDS", b, "", T_SMALL, UI_LEVEL_OK);
}

lv_obj_t *ui_page(lv_obj_t *parent, ui_page_t page, const ui_data_t *d)
{
    M = d->metric;
    lv_obj_t *pg = page_root(parent);
    switch (page) {
    case UI_PAGE_VITALS: page_vitals(pg, d); break;
    case UI_PAGE_TOW:    page_tow(pg, d);    break;
    case UI_PAGE_TRAIL:  page_trail(pg, d);  break;
    case UI_PAGE_TRACK:  page_track(pg, d);  break;
    case UI_PAGE_DIESEL: page_diesel(pg, d); break;
    case UI_PAGE_DIAG:   page_diag(pg, d);   break;
    default: break;
    }
    return pg;
}

/* ------------------------------------------------------------------ banner */
static void banner_snooze_event(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_GESTURE &&
        lv_indev_get_gesture_dir(lv_indev_active()) != LV_DIR_BOTTOM) return;
    if (action_cb) action_cb(UI_ACT_BANNER_SNOOZE, 0);
}

lv_obj_t *ui_banner(lv_obj_t *parent, const char *msg, ui_level_t level)
{
    bool crit = level == UI_LEVEL_CRIT;
    lv_obj_t *b = plain(parent);
    lv_obj_set_size(b, UI_W - 24, crit ? 64 : 50);
    lv_obj_set_pos(b, 12, UI_STATUS_H + 4);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_set_style_bg_color(b, crit ? P.crit : P.warn, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(b, 24, 0);
    lv_obj_set_style_shadow_color(b, lv_color_black(), 0);
    lv_obj_set_style_shadow_opa(b, LV_OPA_70, 0);
    lv_obj_t *l = text(b, crit ? &font_mid : &font_small, crit ? lv_color_white() : P.on_banner, msg);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 20, 0);
    if (!crit) {   /* notices get a close mark; critical alerts are dismissed by swiping down */
        lv_obj_t *x = text(b, &font_mid, P.on_banner, "\xC3\x97");
        lv_obj_align(x, LV_ALIGN_RIGHT_MID, -20, 0);
        on_tap(b, UI_ACT_BANNER_CLOSE, 0);
    } else {
        lv_obj_remove_flag(b, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(b, banner_snooze_event, LV_EVENT_GESTURE, NULL);
        lv_obj_add_event_cb(b, banner_snooze_event, LV_EVENT_LONG_PRESSED, NULL);
    }
    return b;
}

void ui_banner_set_text(lv_obj_t *banner, const char *msg)
{
    lv_obj_t *l = lv_obj_get_child(banner, 0);
    if (l && strcmp(lv_label_get_text(l), msg) != 0) lv_label_set_text(l, msg);
}

/* ------------------------------------------------------------------ setup & settings */
static lv_obj_t *chip(lv_obj_t *parent, const char *s, bool selected)
{
    lv_obj_t *c = plain(parent);
    lv_obj_set_size(c, LV_SIZE_CONTENT, 44);
    lv_obj_set_style_pad_hor(c, 18, 0);
    lv_obj_set_style_radius(c, 22, 0);
    lv_obj_set_style_border_width(c, 2, 0);
    lv_obj_set_style_border_color(c, selected ? P.text : P.line, 0);
    lv_obj_set_style_bg_color(c, selected ? P.text : P.tile, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_t *l = text(c, &font_small, selected ? P.bg : P.text, s);
    lv_obj_center(l);
    return c;
}

/* speedometer error from tire sizes: + means the dash reads low */
static float tire_err_pct(const ui_data_t *d)
{
    if (d->tire_orig_in <= 0 || d->tire_now_in <= 0) return 0;
    return (1.f - d->tire_orig_in / d->tire_now_in) * 100.f;   /* how far below true speed the dash is */
}

static void tire_err_text(char *b, size_t n, float e)
{
    if (fabsf(e) < 0.5f) snprintf(b, n, "Speed matches the dash");
    else snprintf(b, n, "Dash reads %.1f%% %s", (double)fabsf(e), e > 0 ? "low" : "high");
}

lv_obj_t *ui_vehicle_setup(lv_obj_t *parent, const ui_data_t *d)
{
    M = d->metric;
    lv_obj_t *pg = page_root(parent);

    lv_obj_t *card = box(pg, 12, 0, 776, 178);
    caption(card, d->setup_caption ? d->setup_caption : "SELECTED");
    const char *nm = d->setup_name ? d->setup_name : "";
    lv_obj_t *name = text(card, strlen(nm) > 14 ? &font_mid : &font_value, P.value, nm);
    lv_obj_set_pos(name, 16, strlen(nm) > 14 ? 64 : 44);
    lv_obj_t *sub = text(card, &font_small, P.dim, d->setup_sub ? d->setup_sub : "");
    lv_obj_set_width(sub, 500);
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(sub, 18, 116);
    if (d->setup_note && *d->setup_note) {
        lv_obj_t *nt = text(card, &font_label, P.dim, d->setup_note);
        lv_obj_set_width(nt, 500);
        lv_label_set_long_mode(nt, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(nt, 18, 146);
    }
    lv_obj_t *btn = plain(card);
    lv_obj_set_size(btn, 220, 64);
    lv_obj_align(btn, LV_ALIGN_RIGHT_MID, -20, 18);
    lv_obj_set_style_radius(btn, 12, 0);
    lv_obj_set_style_bg_color(btn, P.text, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, 0);
    lv_obj_t *bl = text(btn, &font_small, P.bg, "USE THIS");
    lv_obj_set_style_text_letter_space(bl, 2, 0);
    lv_obj_center(bl);
    on_tap(btn, UI_ACT_USE_VEHICLE, 0);

    char b[64];
    float e = tire_err_pct(d);
    lv_obj_t *tire = box(pg, 12, 190, 300, 226);
    caption(tire, "TIRE SIZE");
    lv_obj_t *ts = text(tire, &font_mid, P.value, d->tire_now ? d->tire_now : "--");
    lv_obj_set_pos(ts, 16, 52);
    snprintf(b, sizeof b, "%.1f\" tall (stock %.1f\")", (double)d->tire_now_in, (double)d->tire_orig_in);
    lv_obj_t *td = text(tire, &font_small, P.dim, b);
    lv_obj_set_pos(td, 18, 98);
    tire_err_text(b, sizeof b, e);
    lv_obj_t *tw = text(tire, &font_small, fabsf(e) >= 2.f ? P.warn : P.dim, b);
    lv_obj_set_pos(tw, 18, 132);
    lv_obj_t *tc = text(tire, &font_label, P.dim, "TAP TO CHANGE");
    lv_obj_set_style_text_letter_space(tc, 2, 0);
    lv_obj_align(tc, LV_ALIGN_BOTTOM_LEFT, 18, -16);
    on_tap(tire, UI_ACT_EDIT_TIRE, 0);

    lv_obj_t *other = box(pg, 324, 190, 464, 226);
    caption(other, d->chips_caption ? d->chips_caption : "OR CHOOSE A DIFFERENT VEHICLE");
    if (d->chips_back) {   /* back to the list of makes */
        lv_obj_t *hit = plain(other);
        lv_obj_set_size(hit, 170, 48);
        lv_obj_align(hit, LV_ALIGN_TOP_RIGHT, 0, 0);
        on_tap(hit, UI_ACT_PICK_CHIP, 255);
        lv_obj_t *al = text(other, &font_label, P.text, "ALL MAKES");
        lv_obj_set_style_text_letter_space(al, 2, 0);
        lv_obj_align(al, LV_ALIGN_TOP_RIGHT, -16, 14);
    }
    lv_obj_t *grid = plain(other);
    lv_obj_set_size(grid, 432, 164);
    lv_obj_set_pos(grid, 16, 52);
    lv_obj_add_flag(grid, LV_OBJ_FLAG_SCROLLABLE);     /* long model lists scroll */
    lv_obj_set_scroll_dir(grid, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(grid, 10, 0);
    lv_obj_set_style_pad_row(grid, 12, 0);
    for (int i = 0; i < d->n_chips && d->chips; i++)
        on_tap(chip(grid, d->chips[i], i == d->chip_sel), UI_ACT_PICK_CHIP, i);
    return pg;
}

static lv_obj_t *step_btn(lv_obj_t *parent, int x, int y, const char *s, int arg)
{
    lv_obj_t *b = plain(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, 160, 72);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_border_width(b, 2, 0);
    lv_obj_set_style_border_color(b, P.line, 0);
    lv_obj_set_style_bg_color(b, P.bg, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_t *l = text(b, &font_value, P.text, s);
    lv_obj_center(l);
    on_tap(b, UI_ACT_TIRE_STEP, arg);
    return b;
}

lv_obj_t *ui_tires(lv_obj_t *parent, const ui_data_t *d)
{
    M = d->metric;
    lv_obj_t *pg = page_root(parent);
    char b[96];
    struct { const char *cap, *hint, *size; float in; int arg; } c[2] = {
        { "ORIGINAL SIZE", "door sticker", d->tire_orig, d->tire_orig_in, 0 },
        { "ON THE TRUCK NOW", "",          d->tire_now,  d->tire_now_in,  2 },
    };
    for (int i = 0; i < 2; i++) {
        lv_obj_t *k = box(pg, 12 + i * 394, 0, 382, 300);
        caption(k, c[i].cap);
        if (*c[i].hint) foot(k, c[i].hint);
        lv_obj_t *sz = text(k, &font_value, P.value, c[i].size ? c[i].size : "--");
        lv_obj_set_pos(sz, 16, 48);
        snprintf(b, sizeof b, "%.1f\" tall", (double)c[i].in);
        lv_obj_t *dl = text(k, &font_small, P.dim, b);
        lv_obj_set_pos(dl, 18, 122);
        step_btn(k, 16, 204, "\xE2\x80\x93", c[i].arg);       /* smaller */
        step_btn(k, 202, 204, "+", c[i].arg + 1);             /* bigger */
    }
    float e = tire_err_pct(d);
    lv_obj_t *r = box(pg, 12, 312, 776, 104);
    caption(r, "SPEEDOMETER");
    if (fabsf(e) < 0.5f) snprintf(b, sizeof b, "Matches the dash");
    else {
        float dash = M ? 100.f : 65.f;
        snprintf(b, sizeof b, "Dash reads %.1f%% %s \xC2\xB7 %d on the dash = %d %s", (double)fabsf(e),
                 e > 0 ? "low" : "high", (int)dash, (int)lroundf(dash * d->tire_now_in / d->tire_orig_in), US);
    }
    lv_obj_t *rl = text(r, &font_mid, fabsf(e) >= 2.f ? P.warn : P.value, b);
    lv_obj_set_pos(rl, 16, 50);
    return pg;
}

lv_obj_t *ui_settings(lv_obj_t *parent, const ui_data_t *d)
{
    M = d->metric;
    lv_obj_t *pg = page_root(parent);
    lv_obj_t *list = box(pg, 12, 0, 776, 416);
    char sync[64];
    snprintf(sync, sizeof sync, "last sync %d days ago \xC2\xB7 29.1 GB free", d->days_since_sync);
    char veh[64];
    snprintf(veh, sizeof veh, "%s", d->vehicle_name && *d->vehicle_name ? d->vehicle_name : "Not set");
    char tires[48];
    if (d->tire_now) snprintf(tires, sizeof tires, "%s \xC2\xB7 %.1f\"", d->tire_now, (double)d->tire_now_in);
    else snprintf(tires, sizeof tires, "Not set");
    const char *rows[UI_ROW_COUNT][2] = {
        [UI_ROW_VEHICLE]    = { "Vehicle",               veh },
        [UI_ROW_TIRES]      = { "Tire size",             tires },
        [UI_ROW_UNITS]      = { "Units",                 M ? "\xC2\xB0" "C \xC2\xB7 km/h \xC2\xB7 bar" : "\xC2\xB0" "F \xC2\xB7 mph \xC2\xB7 psi" },
        [UI_ROW_STAY_AWAKE] = { "Stay awake after shutoff", "10 min" },
        [UI_ROW_LOW_BATT]   = { "Low-battery cutoff",    "12.2 V" },
        [UI_ROW_NIGHT]      = { "Night mode",            d->night_mode_text ? d->night_mode_text : "Auto \xC2\xB7 7 PM \xE2\x80\x93 7 AM" },
        [UI_ROW_WIFI]       = { "Home WiFi & alert limits", "Set up from your phone" },
        [UI_ROW_STORAGE]    = { "Trip storage",          sync },
        [UI_ROW_DEMO]       = { "Demo data",             d->demo_text },
    };
    const int n = d->demo_text ? UI_ROW_COUNT : UI_ROW_DEMO;
    const int rh = 408 / n;
    for (int i = 0; i < n; i++) {
        int y = 4 + i * rh;
        lv_obj_t *hit = plain(list);   /* whole row is the touch target */
        lv_obj_set_pos(hit, 0, y);
        lv_obj_set_size(hit, 772, rh);
        on_tap(hit, UI_ACT_SETTINGS_ROW, i);
        int ty = y + (rh - 26) / 2;
        lv_obj_t *k = text(list, &font_small, P.text, rows[i][0]);
        lv_obj_set_pos(k, 20, ty);
        lv_obj_t *v = text(list, &font_small, i == UI_ROW_DEMO ? P.warn : P.dim, rows[i][1]);
        lv_obj_align(v, LV_ALIGN_TOP_RIGHT, -46, ty);
        lv_obj_t *ch = text(list, &lv_font_montserrat_16, P.dim, LV_SYMBOL_RIGHT);
        lv_obj_align(ch, LV_ALIGN_TOP_RIGHT, -18, ty + 4);
        if (i < n - 1) {
            lv_obj_t *sep = plain(list);
            lv_obj_set_size(sep, 736, 1);
            lv_obj_set_pos(sep, 20, y + rh);
            lv_obj_set_style_bg_color(sep, P.line, 0);
            lv_obj_set_style_bg_opa(sep, LV_OPA_COVER, 0);
        }
    }
    return pg;
}
