// Vehicle profile table. See profiles.h for the source labels.
//
// Adding or correcting a truck: edit the table below, set each value's
// source honestly, and run `make simrun` in tools/mockups (it checks the
// table is consistent). When a value is confirmed on a real truck, change
// its source to SRC_VERIFIED and note the truck in profiles/README.md.
#include "profiles.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *prof_src_name(prof_src_t s)
{
    static const char *n[] = { "none", "guess", "community", "published", "verified" };
    return s <= SRC_VERIFIED ? n[s] : "?";
}

/* ------------------------------------------------------------ makes */
enum { MK_TOYOTA, MK_FORD, MK_GM, MK_RAM, MK_JEEP, MK_NISSAN, MK_GENERIC, MK_COUNT };
static const char *MAKES[MK_COUNT] = { "Toyota", "Ford", "Chevy / GMC", "Ram", "Jeep", "Nissan", "Generic OBD-II" };
int         prof_make_count(void) { return MK_COUNT; }
const char *prof_make_name(int m) { return m >= 0 && m < MK_COUNT ? MAKES[m] : ""; }

/* ------------------------------------------------------------ gear sets */
static const float AC60E[]  = { 3.600f, 2.090f, 1.488f, 1.000f, 0.687f, 0.580f };   /* Tacoma 6AT */
static const float A750F[]  = { 3.520f, 2.042f, 1.400f, 1.000f, 0.716f };           /* 4Runner 5AT */
static const float AB60F[]  = { 3.333f, 1.960f, 1.353f, 1.000f, 0.728f, 0.588f };   /* Tundra 6AT */
static const float R10[]    = { 4.696f, 2.985f, 2.146f, 1.769f, 1.520f, 1.275f, 1.000f, 0.854f, 0.689f, 0.636f }; /* Ford 10R80 / GM 10L80 */
static const float ZF8[]    = { 4.71f, 3.14f, 2.10f, 1.67f, 1.29f, 1.00f, 0.84f, 0.67f };   /* ZF 8HP family (Ram 1500, Jeep) */

/* ------------------------------------------------------------ enhanced PIDs */
/* Toyota ATF temperature, mode 22. From the TacomaWorld owner thread used by the
 * Pi prototype; owners report different request ids working, so all three are tried. */
static const prof_xpid_t TOYOTA_ATF[] = {
    { X_ATF_PAN_C,  { 0x7E0, 0x7E1, 0x701 }, 0x22, 0x1627, F_AB, 1.f / 256, -40, -30, 170, SRC_COMMUNITY,
      "ATF pan temperature" },
    { X_ATF_CONV_C, { 0x7E0, 0x7E1, 0x701 }, 0x22, 0x1628, F_AB, 1.f / 256, -40, -30, 180, SRC_COMMUNITY,
      "ATF temperature after the torque converter" },
};
/* Same family as the Tacoma; nobody has confirmed these ids on this model yet. */
static const prof_xpid_t TOYOTA_ATF_GUESS[] = {
    { X_ATF_PAN_C,  { 0x7E1, 0x7E0, 0x701 }, 0x22, 0x1627, F_AB, 1.f / 256, -40, -30, 170, SRC_GUESS,
      "Assumed same as Tacoma" },
};
/* GM transmission fluid temperature from the TCM. */
static const prof_xpid_t GM_TFT[] = {
    { X_ATF_PAN_C, { 0x7E2, 0, 0 }, 0x22, 0x1940, F_A, 1, -40, -30, 170, SRC_COMMUNITY,
      "Transmission fluid temperature (TCM)" },
};
/* Ford transmission fluid temperature from the PCM. Scaling not confirmed. */
static const prof_xpid_t FORD_TFT[] = {
    { X_ATF_PAN_C, { 0x7E0, 0x7E1, 0 }, 0x22, 0x1E1C, F_AB_S, 1.f / 16, 0, -30, 170, SRC_GUESS,
      "Transmission fluid temperature; scaling unconfirmed" },
};

#define N(a) (int)(sizeof(a) / sizeof *(a))

/* alert limits (°F): ATF warn/crit, converter warn/crit, coolant warn/crit, EGT warn/crit */
#define LIM_TOYOTA  220, 245, 230, 255, 220, 230, 0, 0
#define LIM_GAS     220, 245, 230, 255, 225, 240, 0, 0
#define LIM_DIESEL  220, 245, 230, 255, 225, 240, 1200, 1300

static const profile_t P[] = {
    /* ---------------------------------------------------------------- Toyota */
    { "toyota-tacoma-3g", MK_TOYOTA, "Tacoma 2016\xE2\x80\x93" "23", "Toyota Tacoma",
      "3.5L V6 \xC2\xB7 6-speed automatic \xC2\xB7 4x4", 2016, 2023, false,
      "265/70R16", SRC_PUBLISHED,
      AC60E, N(AC60E), 3.909f, 2.566f, SRC_PUBLISHED,
      LIM_TOYOTA, "USE S4", TOYOTA_ATF, N(TOYOTA_ATF),
      "Trans temp: community data, not yet verified" },
    { "toyota-4runner-5g", MK_TOYOTA, "4Runner 2010\xE2\x80\x93" "24", "Toyota 4Runner",
      "4.0L V6 \xC2\xB7 5-speed automatic \xC2\xB7 4x4", 2010, 2024, false,
      "265/70R17", SRC_COMMUNITY,
      A750F, N(A750F), 3.727f, 2.566f, SRC_COMMUNITY,
      LIM_TOYOTA, "LOWER GEAR", TOYOTA_ATF_GUESS, N(TOYOTA_ATF_GUESS),
      "Trans temp: assumed same as Tacoma (unverified)" },
    { "toyota-tundra-2g", MK_TOYOTA, "Tundra 2014\xE2\x80\x93" "21", "Toyota Tundra",
      "5.7L V8 \xC2\xB7 6-speed automatic \xC2\xB7 4x4", 2014, 2021, false,
      "275/65R18", SRC_GUESS,
      AB60F, N(AB60F), 4.300f, 2.618f, SRC_COMMUNITY,
      LIM_TOYOTA, "LOWER GEAR", TOYOTA_ATF_GUESS, N(TOYOTA_ATF_GUESS),
      "Trans temp: assumed same as Tacoma (unverified)" },

    /* ---------------------------------------------------------------- Ford */
    { "ford-f150-13g", MK_FORD, "F-150 2015+", "Ford F-150",
      "Gas \xC2\xB7 10-speed automatic (6-speed on early trucks)", 2015, 0, false,
      NULL, SRC_NONE, R10, N(R10), 0, 0, SRC_COMMUNITY,
      LIM_GAS, "LOWER GEAR", FORD_TFT, N(FORD_TFT),
      "Gear readout off (axle varies) \xC2\xB7 trans temp unverified" },
    { "ford-ranger-2019", MK_FORD, "Ranger 2019+", "Ford Ranger",
      "2.3L EcoBoost \xC2\xB7 10-speed automatic", 2019, 0, false,
      NULL, SRC_NONE, R10, N(R10), 0, 0, SRC_COMMUNITY,
      LIM_GAS, "LOWER GEAR", FORD_TFT, N(FORD_TFT),
      "Gear readout off (axle varies) \xC2\xB7 trans temp unverified" },
    { "ford-bronco-2021", MK_FORD, "Bronco 2021+", "Ford Bronco",
      "EcoBoost \xC2\xB7 10-speed automatic or 7-speed manual", 2021, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", FORD_TFT, N(FORD_TFT),
      "Gear readout off \xC2\xB7 trans temp unverified" },
    { "ford-superduty-gas", MK_FORD, "Super Duty gas", "Ford Super Duty",
      "6.2L / 7.3L V8 gas \xC2\xB7 F-250/350/450", 2017, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", FORD_TFT, N(FORD_TFT),
      "Gear readout off \xC2\xB7 trans temp unverified" },
    { "ford-superduty-diesel", MK_FORD, "Super Duty diesel", "Ford Super Duty",
      "6.7L Power Stroke diesel \xC2\xB7 F-250/350/450", 2017, 0, true,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_DIESEL, "LOWER GEAR", FORD_TFT, N(FORD_TFT),
      "Soot & DEF not mapped yet \xC2\xB7 trans temp unverified" },

    /* ---------------------------------------------------------------- GM */
    { "gm-1500", MK_GM, "Silverado / Sierra 1500", "Silverado / Sierra 1500",
      "Gas V8 / turbo 4 \xC2\xB7 6, 8 or 10-speed automatic", 2014, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", GM_TFT, N(GM_TFT),
      "Gear readout off \xC2\xB7 trans temp unverified" },
    { "gm-hd-gas", MK_GM, "HD gas", "Silverado / Sierra HD",
      "6.0L / 6.6L gas \xC2\xB7 2500 / 3500", 2015, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", GM_TFT, N(GM_TFT),
      "Trans temp: community data, not yet verified" },
    { "gm-hd-duramax", MK_GM, "HD Duramax", "Silverado / Sierra HD",
      "6.6L Duramax diesel \xC2\xB7 2500 / 3500", 2015, 0, true,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_DIESEL, "LOWER GEAR", GM_TFT, N(GM_TFT),
      "Soot & DEF not mapped yet \xC2\xB7 trans temp unverified" },
    { "gm-colorado", MK_GM, "Colorado / Canyon", "Colorado / Canyon",
      "Gas or 2.8L Duramax \xC2\xB7 6 or 8-speed automatic", 2015, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", GM_TFT, N(GM_TFT),
      "Trans temp unverified \xC2\xB7 2.8L diesel: use Generic" },

    /* ---------------------------------------------------------------- Ram */
    { "ram-1500", MK_RAM, "1500", "Ram 1500",
      "Gas V6 / V8 \xC2\xB7 8-speed automatic", 2013, 0, false,
      NULL, SRC_NONE, ZF8, N(ZF8), 0, 0, SRC_COMMUNITY,
      LIM_GAS, "LOWER GEAR", NULL, 0,
      "Standard OBD-II only for now (no trans temp)" },
    { "ram-hd-gas", MK_RAM, "2500 / 3500 gas", "Ram 2500 / 3500",
      "6.4L HEMI gas", 2014, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", NULL, 0,
      "Standard OBD-II only for now (no trans temp)" },
    { "ram-hd-cummins", MK_RAM, "2500 / 3500 Cummins", "Ram 2500 / 3500",
      "6.7L Cummins diesel", 2013, 0, true,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_DIESEL, "LOWER GEAR", NULL, 0,
      "Soot & DEF not mapped yet \xC2\xB7 standard OBD-II" },

    /* ---------------------------------------------------------------- Jeep */
    { "jeep-wrangler-jl", MK_JEEP, "Wrangler 2018+", "Jeep Wrangler",
      "JL \xC2\xB7 8-speed automatic or 6-speed manual", 2018, 0, false,
      NULL, SRC_NONE, ZF8, N(ZF8), 0, 0, SRC_COMMUNITY,
      LIM_GAS, "LOWER GEAR", NULL, 0,
      "Gear readout off \xC2\xB7 standard OBD-II only for now" },
    { "jeep-gladiator", MK_JEEP, "Gladiator 2020+", "Jeep Gladiator",
      "3.6L V6 or 3.0L diesel \xC2\xB7 8-speed automatic or 6-speed manual", 2020, 0, false,
      NULL, SRC_NONE, ZF8, N(ZF8), 0, 0, SRC_COMMUNITY,
      LIM_GAS, "LOWER GEAR", NULL, 0,
      "Gear readout off \xC2\xB7 standard OBD-II only for now" },

    /* ---------------------------------------------------------------- Nissan */
    { "nissan-frontier", MK_NISSAN, "Frontier", "Nissan Frontier",
      "Gas V6 \xC2\xB7 automatic", 2005, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", NULL, 0, "Standard OBD-II only for now (no trans temp)" },
    { "nissan-titan", MK_NISSAN, "Titan", "Nissan Titan",
      "5.6L V8 gas", 2004, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", NULL, 0, "Standard OBD-II only for now (no trans temp)" },
    { "nissan-titan-xd-gas", MK_NISSAN, "Titan XD gas", "Nissan Titan XD",
      "5.6L V8 gas", 2016, 2024, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", NULL, 0, "Standard OBD-II only for now (no trans temp)" },
    { "nissan-titan-xd-diesel", MK_NISSAN, "Titan XD Cummins", "Nissan Titan XD",
      "5.0L Cummins diesel", 2016, 2019, true,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_DIESEL, "LOWER GEAR", NULL, 0, "Standard OBD-II only (no soot or DEF yet)" },

    /* ---------------------------------------------------------------- Generic */
    { "generic-gas", MK_GENERIC, "Gas", "Generic OBD-II",
      "Any 2008+ gas vehicle \xC2\xB7 standard data only", 0, 0, false,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_GAS, "LOWER GEAR", NULL, 0, "Standard OBD-II: no trans temp or gear" },
    { "generic-diesel", MK_GENERIC, "Diesel", "Generic OBD-II diesel",
      "Any 2010+ diesel \xC2\xB7 standard data only", 0, 0, true,
      NULL, SRC_NONE, NULL, 0, 0, 0, SRC_NONE,
      LIM_DIESEL, "LOWER GEAR", NULL, 0, "Standard OBD-II only" },
};

int prof_count(void) { return N(P); }
const profile_t *prof_get(int i) { return i >= 0 && i < N(P) ? &P[i] : NULL; }
int prof_find(const char *id)
{
    if (!id) return -1;
    for (int i = 0; i < N(P); i++) if (strcmp(P[i].id, id) == 0) return i;
    return -1;
}
int prof_generic(bool diesel) { return prof_find(diesel ? "generic-diesel" : "generic-gas"); }

/* ------------------------------------------------------------ VIN */
int prof_vin_year(char c)
{
    /* position 10: A=2010 ... Y=2030 skipping I O Q U Z; then 1-9 = 2031-2039.
     * (The same letters meant 1980-2009; trucks this old aren't supported.) */
    static const char *L = "ABCDEFGHJKLMNPRSTVWXY";
    c = (char)toupper((unsigned char)c);
    const char *p = strchr(L, c);
    if (c && p) return 2010 + (int)(p - L);
    if (c >= '1' && c <= '9') return 2031 + (c - '1');
    return 0;
}

/* World manufacturer ids (first 3 characters) of the makes we cover. */
static const struct { const char *wmi; int make; } WMI[] = {
    { "JT", MK_TOYOTA }, { "3TM", MK_TOYOTA }, { "5TF", MK_TOYOTA }, { "5TE", MK_TOYOTA },
    { "5TD", MK_TOYOTA }, { "2T", MK_TOYOTA },
    { "1FT", MK_FORD }, { "1FM", MK_FORD }, { "3FT", MK_FORD },
    { "1GC", MK_GM }, { "1GT", MK_GM }, { "2GC", MK_GM }, { "2GT", MK_GM }, { "3GC", MK_GM }, { "3GT", MK_GM },
    { "1C6JJ", MK_JEEP },                        /* Gladiator: before the Ram 1C6 rule */
    { "1C4", MK_JEEP },
    { "1C6", MK_RAM }, { "3C6", MK_RAM }, { "3C7", MK_RAM }, { "1D7", MK_RAM }, { "3D7", MK_RAM },
    { "1N6", MK_NISSAN },
};

/* Model rules where the VIN identifies the model reliably enough (COMMUNITY:
 * matched against owners' VINs, not a manufacturer decoder). '?' = any char. */
static const struct { const char *pattern; const char *profile; } VIN_MODEL[] = {
    { "3TM",        "toyota-tacoma-3g" },   /* Toyota's Baja plant builds only the Tacoma */
    { "JTE?U5JR",   "toyota-4runner-5g" },
    { "1C4HJX",     "jeep-wrangler-jl" },
    { "1C6JJT",     "jeep-gladiator" },
};

static bool vin_match(const char *vin, const char *pat)
{
    for (int i = 0; pat[i]; i++) {
        if (!vin[i]) return false;
        if (pat[i] != '?' && toupper((unsigned char)vin[i]) != pat[i]) return false;
    }
    return true;
}

prof_vin_t prof_from_vin(const char *vin)
{
    prof_vin_t r = { 0, -1, -1 };
    if (!vin || strlen(vin) != 17) return r;
    r.year = prof_vin_year(vin[9]);
    for (unsigned i = 0; i < sizeof WMI / sizeof *WMI; i++)
        if (vin_match(vin, WMI[i].wmi)) { r.make = WMI[i].make; break; }
    for (unsigned i = 0; i < sizeof VIN_MODEL / sizeof *VIN_MODEL; i++) {
        if (!vin_match(vin, VIN_MODEL[i].pattern)) continue;
        int p = prof_find(VIN_MODEL[i].profile);
        const profile_t *pp = prof_get(p);
        /* only if the year is inside the profile's range */
        if (pp && r.year && (pp->year_from == 0 || r.year >= pp->year_from) &&
            (pp->year_to == 0 || r.year <= pp->year_to)) r.profile = p;
        break;
    }
    return r;
}

/* ------------------------------------------------------------ tires */
float prof_tire_diameter(const char *s)
{
    if (!s) return 0;
    while (*s && !isdigit((unsigned char)*s)) s++;       /* skip "LT", "P" */
    char *e;
    double a = strtod(s, &e);
    if (*e == '/') {                                      /* metric: 285/70R17 */
        double asp = strtod(e + 1, &e);
        while (*e && !isdigit((unsigned char)*e)) e++;    /* "R", "ZR" */
        double rim = strtod(e, NULL);
        if (a < 150 || a > 400 || asp < 25 || asp > 90 || rim < 13 || rim > 26) return 0;
        return (float)(rim + 2 * a * asp / 100 / 25.4);
    }
    if (*e == 'x' || *e == 'X') return (a >= 26 && a <= 44) ? (float)a : 0;   /* flotation: 35x12.50R17 */
    return 0;
}

static const char *TIRES[] = {
    "245/75R16", "245/70R17", "265/65R17", "265/70R16", "265/70R17", "265/75R16",
    "275/55R20", "275/65R18", "255/75R17", "255/70R18", "275/70R17", "265/70R18",
    "285/65R18", "285/70R17", "285/75R16", "275/60R20", "255/80R17", "275/70R18",
    "295/70R17", "285/75R17", "275/65R20", "315/70R17", "35x12.50R17", "35x12.50R20",
    "37x12.50R17",
};
static int tire_order[sizeof TIRES / sizeof *TIRES];
static bool tires_sorted;

static void sort_tires(void)
{
    int n = N(TIRES);
    for (int i = 0; i < n; i++) tire_order[i] = i;
    for (int i = 1; i < n; i++)          /* insertion sort by diameter */
        for (int j = i; j > 0 && prof_tire_diameter(TIRES[tire_order[j]]) <
                                 prof_tire_diameter(TIRES[tire_order[j - 1]]); j--) {
            int t = tire_order[j]; tire_order[j] = tire_order[j - 1]; tire_order[j - 1] = t;
        }
    tires_sorted = true;
}

int prof_tire_count(void) { return N(TIRES); }
const char *prof_tire_name(int i)
{
    if (!tires_sorted) sort_tires();
    return i >= 0 && i < N(TIRES) ? TIRES[tire_order[i]] : "";
}
int prof_tire_find(const char *size)
{
    if (!size) return -1;
    for (int i = 0; i < N(TIRES); i++) if (strcmp(prof_tire_name(i), size) == 0) return i;
    return -1;
}
int prof_tire_nearest(float d)
{
    int best = 0;
    for (int i = 1; i < N(TIRES); i++)
        if (fabsf(prof_tire_diameter(prof_tire_name(i)) - d) <
            fabsf(prof_tire_diameter(prof_tire_name(best)) - d)) best = i;
    return best;
}

/* ------------------------------------------------------------ gear */
bool prof_has_gearing(const profile_t *p)
{
    return p && p->gears && p->n_gears > 0 && p->final_drive > 0 && prof_tire_diameter(p->stock_tire) > 0;
}

/* how well a measured ratio r fits gear ratio g: the converter can make the
 * engine turn up to ~15% faster than the gear alone, never much slower */
static float fit(float r, float g)
{
    float e = r / g - 1.f;
    if (e < -0.04f || e > 0.15f) return 1e9f;
    return fabsf(e - 0.03f);
}

prof_gear_t prof_gear(const profile_t *p, float rpm, float ecu_mph, bool prev_low)
{
    prof_gear_t g = { 0, prev_low, false };
    if (!prof_has_gearing(p) || isnan(rpm) || isnan(ecu_mph) || ecu_mph < 2.f || rpm < 400) return g;
    float wheel_rpm = ecu_mph * 1056.f / ((float)M_PI * prof_tire_diameter(p->stock_tire));
    float r = rpm / (wheel_rpm * p->final_drive);

    float bh = 1e9f, bl = 1e9f; int gh = 0, gl = 0;
    for (int i = 0; i < p->n_gears; i++) {
        float fh = fit(r, p->gears[i]);
        if (fh < bh) { bh = fh; gh = i + 1; }
        if (p->low_range > 0 && ecu_mph <= 40.f) {   /* nobody drives 4LO at highway speed */
            float fl = fit(r, p->gears[i] * p->low_range);
            if (fl < bl) { bl = fl; gl = i + 1; }
        }
    }
    bool hi_ok = bh < 1e8f, lo_ok = bl < 1e8f;
    if (hi_ok && lo_ok) { g.low_range = prev_low; g.gear = prev_low ? gl : gh; g.sure = false; }
    else if (hi_ok)     { g.low_range = false; g.gear = gh; g.sure = true; }
    else if (lo_ok)     { g.low_range = true;  g.gear = gl; g.sure = true; }
    return g;
}
