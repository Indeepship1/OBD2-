# UI mockup renderer

Renders every screen in `ui/` to PNG with the real LVGL 9.2 software renderer at the
Waveshare 4.3B's native 800×480, RGB565. The output lands in `out/`; copies are in
`docs/mockups/`.

```bash
# LVGL 9.2.2 source, e.g. via PlatformIO:  pio pkg install -g --storage-dir libs -l "lvgl/lvgl@9.2.2"
make LVGL_DIR=path/to/lvgl
```

Fonts in `ui/fonts/` are generated from Inter (SIL Open Font License) by `make_fonts.sh`.
