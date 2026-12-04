# UI mockup renderer

Renders every screen in `ui/` to PNG with the real LVGL 9.2 software renderer at the
Waveshare 4.3B's native 800×480, RGB565. The output lands in `out/`; copies are in
`docs/mockups/`.

```bash
# LVGL 9.2.2 source, e.g. via PlatformIO:  pio pkg install -g --storage-dir libs -l "lvgl/lvgl@9.2.2"
make LVGL_DIR=path/to/lvgl
```

## Touch test (steps 3–4)

`make simrun LVGL_DIR=...` first checks the vehicle profile table and the VIN, tire and gear math. Then it runs the real app layer (`ui/app.c`) on simulated data with a scripted finger and fake time, finding buttons by their text. It checks:

- the VIN suggestion, make → model picking and the tire screen
- true-speed correction, gear and 4LO worked out from rpm
- swiping, including snap-back on a short drag and swiping back right after hitting the last page
- the hold-for-settings gesture, metric units and night mode
- the towing alert, its beeps and snoozing it by swiping the banner down
- switching to a diesel truck (adds the Diesel page) and the not-synced notice

It saves screenshots as `out/s4-*.png` (copies in `docs/step4/`) and exits non-zero if any check fails.

Fonts in `ui/fonts/` are generated from Inter (SIL Open Font License) by `make_fonts.sh`.
