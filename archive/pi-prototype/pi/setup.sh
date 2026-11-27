#!/bin/bash
# One-time setup on a fresh Raspberry Pi OS (Bookworm, desktop) install.
# Run from the repo:  bash pi/setup.sh
# Assumes user "pi" and that this folder is copied to /home/pi/tacoma-monitor.
set -euo pipefail
APP=/home/pi/tacoma-monitor

sudo apt-get update
sudo apt-get install -y python3-venv chromium-browser curl bluez

python3 -m venv "$APP/.venv"
"$APP/.venv/bin/pip" install -r "$APP/backend/requirements.txt"

sudo cp "$APP/pi/tacoma-monitor.service" /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now tacoma-monitor

mkdir -p /home/pi/.config/labwc
grep -q kiosk.sh /home/pi/.config/labwc/autostart 2>/dev/null || \
  echo "$APP/pi/kiosk.sh &" >> /home/pi/.config/labwc/autostart

cat <<MSG

Done. Remaining manual step for a Bluetooth adapter (one time, truck ignition ON):
  bluetoothctl            then:  scan on  ->  pair <MAC>  ->  trust <MAC>  ->  quit
  sudo rfcomm bind 0 <MAC>        (add this line to /etc/rc.local so it survives reboot)

USB adapters (e.g. OBDLink EX) need none of that: edit
/etc/systemd/system/tacoma-monitor.service to use --obd /dev/ttyUSB0.

Reboot to start the kiosk display.
MSG
