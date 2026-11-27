#!/bin/bash
# Full-screen display at boot (Raspberry Pi OS Bookworm, Wayland/labwc).
# Started from ~/.config/labwc/autostart, see pi/setup.sh.

# wait for the service so the first paint has data
for i in $(seq 1 30); do
  curl -s -o /dev/null http://127.0.0.1:8080/ && break
  sleep 1
done

exec chromium-browser \
  --kiosk --noerrdialogs --disable-infobars --no-first-run \
  --disable-session-crashed-bubble --disable-features=Translate \
  --check-for-update-interval=31536000 \
  --overscroll-history-navigation=0 --disable-pinch \
  "http://127.0.0.1:8080/"
