# Plan (approved)

Each step is approved by the owner before it starts.

| # | Step | Status |
|---|---|---|
| 1 | Repo setup: firmware scaffold builds, docs, Pi prototype archived | **done** |
| 2 | Page mockups at 800×480, rendered with LVGL: Vitals, Tow, Trail, Track, Diesel, Diag, vehicle picker, settings, day/night, alert ([docs/mockups](mockups/)) | **done** (approved) |
| 3 | Display firmware with simulated data: finger-following swipe, alerts, night mode, vehicle picker ([docs/step3](step3/)) | **done** (approved); not yet run on a board |
| 4 | Vehicle profiles: generic mode, 2020 Tacoma TRD Off-Road in full, other makes incl. diesel, each value marked verified/unverified ([profiles](../profiles/README.md), [docs/step4](step4/)) | **ready for review**: builds; desktop tests pass |
| 5 | Truck interface firmware: CAN + ISO-TP, polling scheduler, GPS, microSD trip log, power management. Desk-tested against `desk-truck/` | — |
| 6 | Build guide, wiring diagram, bench checklist incl. sleep-current measurement | — |
| 7 | Truck test drive | — |
| 8 | Enclosure / mount (location decided later, airbag zones checked against the owner's manual) | deferred |
| 9 | Home-WiFi sync, cloud storage, trip map viewer (separate plan) | — |

## Decisions

**Hardware**
- One board: Waveshare ESP32-S3-Touch-LCD-4.3B. No second board in the truck.
- Powered from the OBD port through a Y-splitter, with an inline fuse. Nothing on the truck is cut, drilled or wired in.
- The spare ESP-WROOM-32 is the desk "fake truck" used for testing.

**Screen**
- Shows only what the factory cluster doesn't. No speedometer, tach, fuel gauge, range or MPG.
- Finger-following swipe between pages.
- Amber means keep an eye on it; red plus a banner means act now. A beeper sounds for alerts.

**Power**
- Stays awake 10 minutes after shutoff to save and upload, extended while an upload is running (30-minute cap).
- Then deep sleep.
- Stops waking if the battery is below 12.2 V.
- Sleep current must be under 100 mA (target under 20). If it measures higher, add a hardware cutoff circuit.

**Storage**
- microSD, one file per trip, written every ~10 s.
- Must hold at least 1 month without syncing. Unsynced trips are never deleted.
- Amber "not synced" notice after 2.5 weeks (17.5 days) without a sync.

**GPS**
- Antenna inside the screen housing; external antenna as fallback.
- Connects over I2C (the 4.3B has no free UART).

**Vehicles**
- Generic mode for any 2008+ gas or diesel vehicle.
- Enhanced profiles: Toyota Tacoma/4Runner/Tundra; Ford F-150/Ranger/Bronco/Super Duty; Chevy/GMC Silverado/Sierra/Colorado/Canyon incl. HD; Ram 1500/2500/3500; Jeep Gladiator/Wrangler; Nissan Frontier/Titan incl. XD.
- Chassis cabs over 14,000 lb (J1939) are out of scope.

**Software**
- Open-source libraries, preferring MIT/Apache: LVGL, ESP-IDF TWAI, isotp-c; OBDb as a data source.
- Truck interface (from reviewing CANgauge-core, which has no license, so ideas only, no code): auto-detect 11-bit/29-bit addressing and 500/250 kbit/s, scan supported PIDs, read the VIN to suggest a profile, request up to 6 PIDs per message.
- GPS hardware: u-blox NEO-M8N (UART) + SC16IS750 I2C-to-UART bridge.
