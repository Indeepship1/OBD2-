# obd2-sensor

A low-cost OBD-II monitor for trucks, built on an ESP32-S3 with a 4.3" touchscreen. It plugs into the OBD port and shows what the factory cluster doesn't: transmission temperature, exact coolant temperature, battery voltage, gear, elevation and heading, diesel data, and trouble codes. You swipe between pages. It records every trip with GPS on a microSD card and syncs over your home WiFi after you park.

First vehicle: a 2020 Toyota Tacoma TRD Off-Road V6. The design supports other trucks through vehicle profiles.

**Status:** steps 1–3 of [the plan](docs/plan.md) are done; step 4 ([vehicle profiles](profiles/README.md)) is ready for review. Everything builds and passes the desktop tests, but hasn't run on a board yet. Nothing reads a truck yet: the screen shows simulated data.

## Using the display

- **First boot:** the VIN suggests your vehicle. Check it or pick another (make, then model), set your tires (**TAP TO CHANGE**), then tap **USE THIS**. All of it is saved.
- **Swipe** left or right to change pages. The page follows your finger.
- **Hold the status bar** (top strip) for 1 second to open **Settings**. Tap **<** to go back.
- **Critical alert** (red banner, 3 beeps, repeated every minute): swipe the banner down, or hold it, to snooze it for 5 minutes.
- **Notices** (amber): tap to close.
- **Settings → Tire size:** original (door sticker) and current size; true speed is corrected for the difference.
- **Settings → Units:** °F/mph/psi or °C/km/h/bar.
- **Settings → Night mode** cycles Auto (7 PM–7 AM) / Always on / Off.
- **Settings → Demo data** switches the simulated scenario: highway, towing (trans temperature climbs into a red alert after about 2½ minutes), trail in 4LO, diesel example, not synced for 18 days.
- **Serial monitor** (115200): `n` next scenario, `r` clear saved settings and reboot, `s` status.

## Layout

| Folder | Contents |
|---|---|
| `firmware/` | Main firmware for the Waveshare ESP32-S3-Touch-LCD-4.3B (PlatformIO, Arduino framework): board drivers and the LVGL setup |
| `ui/` | Screens, app logic (swipe, alerts, settings), [vehicle profiles](profiles/README.md) and the data simulator. Plain LVGL, shared by the firmware and the desktop tools |
| `desk-truck/` | Firmware for a spare ESP-WROOM-32 that imitates a truck on the desk, for testing without the vehicle |
| `profiles/` | [Profile list, sources and how to add a truck](profiles/README.md) (the data is in `ui/profiles.c`) |
| `enclosure/` | 3D-printable housing (deferred) |
| `docs/` | [Plan and decisions](docs/plan.md), [hardware notes](docs/hardware.md), [mockups](docs/mockups/), [step 3](docs/step3/) and [step 4](docs/step4/) screenshots |
| `tools/mockups/` | Desktop renderer for the mockups and the step 3 touch test |
| `archive/pi-prototype/` | Earlier Raspberry Pi prototype (web display + Python OBD reader), kept for its design notes and Tacoma math |

## Build

```bash
pip install platformio
cd firmware && pio run        # main board
cd desk-truck && pio run      # desk test board
pio run -t upload             # flash over USB-C

# desktop: render mockups and run the touch test (needs gcc and LVGL 9.2.2 source)
cd tools/mockups && make LVGL_DIR=path/to/lvgl && make simrun LVGL_DIR=path/to/lvgl
```

## Parts (Amazon)

| Part | Approx. |
|---|---|
| Waveshare ESP32-S3-Touch-LCD-4.3B (the **B** version, with the 7–36 V terminal) | $35–45 |
| OBD2 Y-splitter (1 male → 2 female) | $8–12 |
| OBD2 16-pin male plug with open wires | $8–10 |
| Inline mini blade fuse holder + 2 A fuses | $6–8 |
| SanDisk High Endurance microSD 32 GB | $10–15 |
| 5 V active buzzer | $5–7 |
| SN65HVD230 CAN transceiver (for desk testing with the WROOM) | $7–10 |
| CR1220 or CR2032 coin cell for the RTC socket (check the socket size) | $3 |
| GPS: u-blox NEO-M8N module (with antenna socket) + SC16IS750 I2C-to-UART bridge board | ~$20 |
