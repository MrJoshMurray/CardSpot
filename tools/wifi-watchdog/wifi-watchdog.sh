#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Wi-Fi watchdog for the Cardputer Zero.
#
# Every CHECK_S seconds: is the interface up with a default route, and does the
# gateway answer a ping? If not, it escalates on how long the link has been
# down, so it doesn't fight NetworkManager's own roaming/reconnect:
#   DOWN1 s: nmcli device reconnect
#   DOWN2 s: restart wpa_supplicant + NetworkManager
#   DOWN3 s: reload the brcmfmac Wi-Fi driver, restart NetworkManager
#   DOWN4 s: reboot if REBOOT=1, otherwise start again from step 1
# Settings can be overridden in /etc/default/wifi-watchdog.
IFACE=wlan0
CHECK_S=20
DOWN1=120   # 2 min
DOWN2=240   # 4 min
DOWN3=360   # 6 min
DOWN4=600   # 10 min
REBOOT=0
DRY_RUN=0
[ -r /etc/default/wifi-watchdog ] && . /etc/default/wifi-watchdog

log() { echo "$*"; }
act() { log "ACTION: $*"; [ "$DRY_RUN" = 1 ] || "$@" || log "ACTION failed: $*"; }

healthy() {
    local gw
    [ "$(cat /sys/class/net/$IFACE/operstate 2>/dev/null)" = up ] || { why="link down"; return 1; }
    gw=$(ip -4 route show default dev "$IFACE" | awk '{print $3; exit}')
    [ -n "$gw" ] || { why="no default route"; return 1; }
    ping -c1 -W3 -I "$IFACE" "$gw" >/dev/null 2>&1 && return 0
    ping -c2 -W3 -I "$IFACE" "$gw" >/dev/null 2>&1 && return 0
    why="gateway $gw not answering"; return 1
}

reload_driver() {
    local m
    # Vendor helper modules (kernel 6.x) hold brcmfmac; unload whichever are loaded.
    for m in brcmfmac_wcc brcmfmac_cyw brcmfmac_bca brcmfmac; do
        grep -qs "^$m " /proc/modules && act modprobe -r "$m"
    done
    sleep 2
    act modprobe brcmfmac
    sleep 3
    act systemctl restart NetworkManager
}

down_since=0   # uptime (s) of the first failed check, 0 while healthy
step=0         # last step taken in this outage
log "started (iface=$IFACE check=${CHECK_S}s steps=${DOWN1}/${DOWN2}/${DOWN3}/${DOWN4}s reboot=$REBOOT dry_run=$DRY_RUN)"
while true; do
    now=$(cut -d. -f1 /proc/uptime)
    if healthy; then
        [ "$down_since" -gt 0 ] && log "recovered after $((now - down_since)) s down"
        down_since=0; step=0
    else
        [ "$down_since" -eq 0 ] && down_since=$now
        down=$((now - down_since))
        log "check failed (${down} s down): $why"
        if [ "$step" -lt 1 ] && [ "$down" -ge "$DOWN1" ]; then
            step=1; act nmcli device reconnect "$IFACE"
        elif [ "$step" -lt 2 ] && [ "$down" -ge "$DOWN2" ]; then
            step=2; act systemctl restart wpa_supplicant NetworkManager
        elif [ "$step" -lt 3 ] && [ "$down" -ge "$DOWN3" ]; then
            step=3; reload_driver
        elif [ "$down" -ge "$DOWN4" ]; then
            if [ "$REBOOT" = 1 ]; then
                act systemctl reboot
            else
                log "still down after ${down} s, starting the steps again"
                down_since=$now; step=0
            fi
        fi
    fi
    sleep "$CHECK_S"
done
