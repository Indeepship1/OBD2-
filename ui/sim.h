// Simulated truck data for step 3 (display firmware without a truck).
// Produces a ui_data_t snapshot that changes over time, for a few driving
// scenarios. Replaced by real CAN/GPS data in step 5.
#pragma once

#include <stdint.h>
#include "ui.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SIM_HIGHWAY,      /* 65 mph cruise, everything normal */
    SIM_TOWING,       /* long grade with a trailer: trans temp climbs into a red alert */
    SIM_TRAIL,        /* 4LO crawl at altitude, pending check-engine code */
    SIM_DIESEL,       /* diesel example truck, DPF regen */
    SIM_NOT_SYNCED,   /* highway, but 18 days since the last sync */
    SIM_COUNT
} sim_scenario_t;

void        sim_set_scenario(sim_scenario_t s, uint32_t now_ms);
void        sim_next_scenario(uint32_t now_ms);
const char *sim_scenario_name(void);

/* Fill *d for time now_ms. Strings in *d stay valid until the next call. */
void        sim_step(ui_data_t *d, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
