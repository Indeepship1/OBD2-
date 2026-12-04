# UI mockup renderer

Renders every screen in `ui/` to PNG with the real LVGL 9.2 software renderer at the
Waveshare 4.3B's native 800×480, RGB565. The output lands in `out/`; copies are in
`docs/mockups/`.

```bash
# LVGL 9.2.2 source, e.g. via PlatformIO:  pio pkg install -g --storage-dir libs -l "lvgl/lvgl@9.2.2"
make LVGL_DIR=path/to/lvgl
```

## Step 3 touch test

`make simrun LVGL_DIR=...` runs the real app layer (`ui/app.c`) on simulated data with a scripted finger and fake time. It checks the vehicle picker, swiping (including snap-back on a short drag), the hold-for-settings gesture, the towing alert and its beeps, snoozing by swiping the banner down, night mode, the diesel page and the not-synced notice. It saves screenshots as `out/s3-*.png` (copies in `docs/step3/`) and exits non-zero if any check fails.

Fonts in `ui/fonts/` are generated from Inter (SIL Open Font License) by `make_fonts.sh`.
