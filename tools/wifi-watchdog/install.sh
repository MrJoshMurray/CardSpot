#!/bin/bash
# Run with: sudo ./install.sh
set -e
cd "$(dirname "$0")"
[ "$(id -u)" = 0 ] || { echo "run with sudo"; exit 1; }
install -m 755 wifi-watchdog.sh /usr/local/sbin/wifi-watchdog
install -m 644 wifi-watchdog.service /etc/systemd/system/wifi-watchdog.service
[ -e /etc/default/wifi-watchdog ] || install -m 644 wifi-watchdog.default /etc/default/wifi-watchdog
systemctl daemon-reload
systemctl enable wifi-watchdog
systemctl restart wifi-watchdog
systemctl --no-pager status wifi-watchdog | head -5
echo "Installed. Log: journalctl -u wifi-watchdog -f"
