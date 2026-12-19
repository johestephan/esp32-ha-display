#!/bin/bash
# Self-healing launcher for the Arduino UNO Q Home Assistant Touchscreen daemon.
# Safe to call from both @reboot and * * * * * cron via flock.

LOCKFILE="/tmp/ha_touchscreen.lock"
APP_DIR="/home/arduino/ha_touchscreen"
LOGFILE="$APP_DIR/daemon.log"

exec 9>"$LOCKFILE"
if ! flock -n 9; then
    exit 0
fi

cd "$APP_DIR" || exit 1
export PYTHONUNBUFFERED=1
export HA_TOUCH_DIR="$APP_DIR"

while true; do
    echo "[watchdog] $(date -Is) starting ha_touch_daemon.py" >> "$LOGFILE"
    /usr/bin/python3 "$APP_DIR/ha_touch_daemon.py" >> "$LOGFILE" 2>&1
    rc=$?
    echo "[watchdog] $(date -Is) exited with code $rc, restarting in 3s..." >> "$LOGFILE"
    sleep 3
done
