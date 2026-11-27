# Tacoma Monitor: OBD-II display for a 2020 Toyota Tacoma

A dash-mounted screen that reads the truck's OBD-II port and shows the driver
what the factory cluster doesn't: **transmission fluid temperature**, exact
coolant temperature, battery voltage, live and trip MPG, the gear you're in, and
trouble codes. It's built so the next phase can log every drive and sync it to
the cloud once the truck gets home to your WiFi.

**Phase 1 (this folder): the display, plus a live OBD reader.**
Phase 2: on-device trip storage. Phase 3: syncing when the truck reaches home WiFi.

| Drive | Drive, critical alert |
|---|---|
| ![Drive](docs/screens/drive.png) | ![Alert](docs/screens/drive-alert.png) |
| **Tow** | **Trail** |
| ![Tow](docs/screens/tow.png) | ![Trail](docs/screens/trail.png) |
| **Diagnostics** | **Night palette** |
| ![Diagnostics](docs/screens/diag.png) | ![Night](docs/screens/drive-night.png) |

## Try it now (no truck needed)

```bash
cd obd2-monitor/display
python3 -m http.server 8000
# open http://localhost:8000/?sim&pointer
```

The simulator models a 2020 Tacoma V6 (AC60E gear ratios, 3.909 axle, 265/70R16
tires) and runs through four scenarios: city, highway, towing up a grade
(trans temp climbs until the alert fires), and a 4LO trail crawl at about 7,000 ft.

Useful URL options: `?sim` (simulator) · `&scenario=tow|highway|city|trail` ·
`&fast=8` (8× speed) · `&page=tow` · `&night=1` / `&night=0` · `&pointer` (show mouse cursor).
Controls: click or tap the **left/right third** of the screen to change pages, or use
← → / 1-4 on a keyboard. **n** toggles night mode.

## Hardware

| Part | Recommendation | Notes |
|---|---|---|
| Computer | Raspberry Pi 4 (2 GB+) or Pi 5 | Has the WiFi needed for phase 3's home sync |
| OBD adapter | **OBDLink EX** (USB) or **OBDLink MX+** (Bluetooth) | Avoid $10 ELM327 clones: they're slow and often fail on Toyota mode-22 requests (trans temp) |
| Screen | 5" 800×480 or 7" 1024×600 HDMI/DSI touchscreen | The layout scales to either. Get a high-brightness (≥500 nit) panel, or you won't read it in daylight |
| Power | 12V→5V 3A buck converter on an **ignition-switched** fuse (add-a-fuse) | See the warning below |
| Mount | Dash-top, near your line of sight | Vehicle-specific dash mounts are made for the 2016–2023 Tacoma; keep it off the airbag panel |

**OBD port location:** driver's side, under the dash, left of the steering column.

> **Power warning:** the Tacoma's OBD port has power all the time. A Pi left on it
> will drain the battery in a few days. For now, power the Pi from an
> ignition-switched circuit. Phase 3 (WiFi sync) needs the Pi to stay on a few
> minutes after shutoff, which calls for a power board with ignition sensing
> and delayed shutdown. We'll pick that hardware in phase 3.

## Running on the truck

```bash
# on the Pi (Raspberry Pi OS Bookworm desktop), with this folder copied to /home/pi/tacoma-monitor
bash pi/setup.sh          # installs deps, systemd service, kiosk autostart
```

Or by hand:

```bash
cd backend
pip install -r requirements.txt
python server.py --obd /dev/ttyUSB0    # or /dev/rfcomm0 (Bluetooth), or omit to auto-detect
# open http://localhost:8080/
```

`--host 0.0.0.0` lets a phone on the Pi's network act as the screen instead.

## Customizing to *your* Tacoma

Everything truck-specific is in [`display/profile.js`](display/profile.js):

- **`engine`**: `"V6"` (3.5L 2GR-FKS, redline 6,000) or `"I4"` (2.7L 2TR-FE, redline 5,200). Sets the shift light, gear math, and whether bank 2 fuel trims are shown.
- **`transmission`**: `"AC60E"` 6-speed automatic (default) or `"6MT"`.
- **`actualTireDiameterIn`**: **set this if you've changed tire size.** On bigger tires the ECU (and your factory speedometer) reads low. The display corrects speed, trip miles, and MPG. Example: 285/70R17 ≈ 32.7" makes the stock speedo read about 6.4% low.
- **`limits`**: alert thresholds. Defaults: coolant amber 220°F, red 230°F. ATF pan amber 220°F, red 245°F. Battery red under 11.8V while the engine runs.

## How it works

```
 OBD port ──► OBDLink adapter ──► backend/obd_reader.py ──► backend/server.py ──WebSocket──► display/ (Chromium kiosk)
                                  (python-OBD, thread)       (aiohttp, 10 Hz)                app.js: derived values,
                                  standard PIDs +                                            alerts, rendering
                                  Toyota mode-22 ATF temp
```

- **Raw values travel; derived values are computed on the display.** The backend sends what the ECU reports. Gear, MPG, trip, range, and elevation are computed in `app.js`. Phase 2 will store the raw stream, so stored trips can be re-analyzed later.
- **Transmission temperature** uses Toyota mode-22 PIDs `22 1627` (pan) and `22 1628` (post-converter). These are community-sourced, not from Toyota. Owners report different request headers working, so the reader tries `7E0`, `7E1`, and `701` at startup and keeps whichever returns a plausible value. If none answers, those tiles show `--` and everything else keeps working.
- **Gear** isn't in generic OBD. It's worked out from RPM ÷ wheel speed against the AC60E ratios, and also checks the 2.566 4LO transfer-case ratio (the status bar shows `4LO`). When the torque converter is slipping it shows `–` instead of guessing.
- **MPG** comes from MAF airflow (stoichiometric gasoline). Expect it to land within roughly 5% of pump math.
- **Elevation** comes from the barometric-pressure PID. It's good to about ±200 ft depending on weather, which is enough for "how high is this pass".

Design decisions for the driver-facing screen are in [`docs/display-design.md`](docs/display-design.md).

## Status / verified

- ✅ Display tested in headless Chromium at 800×480 and 1024×600, all four pages, day and night, simulated warning and critical alerts
- ✅ Backend tested end to end against an ELM327 emulator (CAN 11-bit/500k, like the Tacoma): connects, polls, drops unsupported PIDs, streams to the display
- ⚠️ **Not yet tested on a real 2020 Tacoma.** The first drive should confirm which ATF header your truck answers on (it's logged at startup) and that fuel level and bank-2 trims respond.

## Roadmap

1. ~~Display + live reader~~ (this)
2. **Trip storage**: write raw frames to SQLite on the Pi, with trip start and stop on ignition
3. **Home sync**: detect the home WiFi SSID, upload new trips to a cloud endpoint, keep the Pi powered until upload finishes
4. Nice-to-haves: IMU for pitch/roll on the Trail page, GPS track, a physical page button on a GPIO pin
