// Vehicle profiles (step 4).
//
// A profile says what the monitor knows about one truck: stock tire,
// gearing (for the gear readout and 4LO detection), alert limits, and the
// manufacturer-specific readings ("enhanced PIDs") to ask for on top of
// standard OBD-II. Every value records where it came from, because a lot of
// enhanced-PID data on the internet is unconfirmed:
//
//   SRC_VERIFIED   read correctly on a real truck by this project
//   SRC_PUBLISHED  manufacturer spec (brochure, service manual, window sticker)
//   SRC_COMMUNITY  forums / open PID databases, not yet confirmed here
//   SRC_GUESS      placeholder; expect to change
//
// Plain C, no hardware: used by the firmware, the desktop tests and step 5's
// truck interface (which will send the PID requests listed here).
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { SRC_NONE, SRC_GUESS, SRC_COMMUNITY, SRC_PUBLISHED, SRC_VERIFIED } prof_src_t;
const char *prof_src_name(prof_src_t s);

/* What a reading means. Values are converted to these units. */
typedef enum {
    X_ATF_PAN_C, X_ATF_CONV_C, X_EGT_C, X_DPF_SOOT_PCT, X_DEF_PCT, X_GEAR,
} prof_xkind_t;

/* raw -> value: value = raw * scale + offset, where raw is
 *   F_A      byte A (unsigned)
 *   F_AB     A*256+B (unsigned)
 *   F_AB_S   A*256+B (signed 16-bit) */
typedef enum { F_A, F_AB, F_AB_S } prof_formula_t;

typedef struct {
    prof_xkind_t kind;
    uint16_t tx[3];         /* request CAN ids (11-bit) to try in order, 0 = unused;
                               the reply comes from tx + 8. Step 5 keeps the first that answers. */
    uint8_t mode;           /* 0x21 or 0x22 */
    uint16_t pid;
    prof_formula_t formula;
    float scale, offset;
    float min_ok, max_ok;   /* plausibility range; outside = ignore the reply */
    prof_src_t src;
    const char *note;
} prof_xpid_t;

typedef struct {
    const char *id;           /* stable key saved on the device, e.g. "toyota-tacoma-3g" */
    int make;                 /* index into prof_make_name() */
    const char *chip;         /* short name for the picker chip: "Tacoma 2016-23" */
    const char *name;         /* "Toyota Tacoma" */
    const char *detail;       /* "3.5L V6 · 6-speed automatic · 4x4" */
    int year_from, year_to;   /* 0 = open */
    bool diesel;

    const char *stock_tire;   /* "265/70R16"; NULL = ask the owner */
    prof_src_t tire_src;

    /* gearing: all three needed for the gear readout */
    const float *gears; int n_gears;
    float final_drive;        /* 0 = varies by trim: gear readout off */
    float low_range;          /* transfer case low ratio; 0 = none / unknown */
    prof_src_t gear_src;

    /* alert limits, °F */
    float atf_warn, atf_crit, conv_warn, conv_crit, cool_warn, cool_crit, egt_warn, egt_crit;
    const char *shift_advice; /* critical trans banner suffix: "USE S4" */

    const prof_xpid_t *xpids; int n_xpids;
    const char *note;         /* shown on the setup card */
} profile_t;

/* ------------------------------------------------------------ table */
int              prof_count(void);
const profile_t *prof_get(int i);
int              prof_find(const char *id);          /* -1 if not found */
int              prof_generic(bool diesel);          /* index of the generic gas/diesel profile */

int         prof_make_count(void);
const char *prof_make_name(int make);

/* ------------------------------------------------------------ VIN */
typedef struct {
    int year;          /* 0 = unknown */
    int make;          /* -1 = unknown */
    int profile;       /* -1 = make known but model not decodable from the VIN */
} prof_vin_t;

prof_vin_t prof_from_vin(const char *vin);
int        prof_vin_year(char c);    /* model-year character (position 10) -> year, 0 if invalid */

/* ------------------------------------------------------------ tires */
/* Diameter in inches from "285/70R17", "LT285/70R17" or "35x12.50R17". 0 if unparseable. */
float       prof_tire_diameter(const char *size);
int         prof_tire_count(void);            /* common sizes, sorted by diameter */
const char *prof_tire_name(int i);
int         prof_tire_find(const char *size); /* -1 if not in the list */
int         prof_tire_nearest(float diameter_in);

/* ------------------------------------------------------------ gear */
typedef struct { int gear; bool low_range; bool sure; } prof_gear_t;

/* Gear from engine rpm and the vehicle's reported speed (which the ECU bases
 * on the stock tire). prev_low keeps 4LO/4HI when a ratio fits both.
 * gear = 0 when it doesn't match (shifting, converter slipping, clutch in). */
prof_gear_t prof_gear(const profile_t *p, float rpm, float ecu_mph, bool prev_low);
bool        prof_has_gearing(const profile_t *p);

#ifdef __cplusplus
}
#endif
