#!/bin/bash
# Run with: sudo ./uninstall.sh
[ "$(id -u)" = 0 ] || { echo "run with sudo"; exit 1; }
systemctl disable --now wifi-watchdog
rm -f /usr/local/sbin/wifi-watchdog /etc/systemd/system/wifi-watchdog.service /etc/default/wifi-watchdog
systemctl daemon-reload
echo "Removed."
