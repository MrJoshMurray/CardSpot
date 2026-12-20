# Wi-Fi watchdog

An optional systemd service for the Cardputer Zero that brings Wi-Fi back when
it drops, so CardSpot can run unattended. It is not part of the CardSpot
package and doesn't touch CardSpot.

Every 20 s it checks that `wlan0` is up, has a default route and that the
gateway answers a ping. If the link stays down it steps up:

| Down for | Action |
|---|---|
| 2 min | `nmcli device reconnect wlan0` |
| 4 min | restart `wpa_supplicant` and `NetworkManager` |
| 6 min | reload the `brcmfmac` Wi-Fi driver, restart `NetworkManager` |
| 10 min | reboot if `REBOOT=1`, otherwise start again from 2 min |

Reboot is off by default because it stops the hotspot. The first two minutes
are left to NetworkManager, which often recovers from a roam by itself.

## Install

Copy this folder to the Cardputer, then:

    sudo ./install.sh
    journalctl -u wifi-watchdog -f

Settings live in `/etc/default/wifi-watchdog` (kept on reinstall). Remove with
`sudo ./uninstall.sh`.
