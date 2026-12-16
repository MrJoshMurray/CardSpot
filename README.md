# DMR Hotspot

A DMR hotspot for the **Cardputer Zero**. It runs G4KLX's [MMDVMHost](https://github.com/g4klx/MMDVM-Host) inside the
app and logs straight in to a DMR master (BrandMeister, TGIF, or any Homebrew server) over WiFi or Ethernet. The modem is
an MMDVM_HS hat on an [ESP32-S3-BRIDGE](https://github.com/MrJoshMurray/ESP32-S3-BRIDGE) board, plugged into one of
the Cardputer's USB ports. You need an amateur radio licence to transmit.

The hotspot runs while the app is open and stops when you exit. It is DMR only.

![Status](screenshot/dmr-hotspot-status.png) ![Settings](screenshot/dmr-hotspot-settings.png)

## First run

1. Put the hat on the bridge and plug the bridge's USB-C into the Cardputer.
2. Open the app and press `8` for Settings. Set your callsign, DMR ID, frequency, and your network's hotspot password
   (on BrandMeister that is the *Hotspot Security* password from SelfCare, not your login).
3. Press `ESC`. The settings are saved and the hotspot restarts with them.

The **Modem** and **Network** lights go green when the hat has answered and the master has accepted the login.

## Keys

| Key | What it does |
| --- | --- |
| `4` `5` `6` | Status / Log / Info |
| `7` | Start or stop the hotspot |
| `8` | Settings |
| `F` / `X` | Scroll the log |
| `U` / `I` | Dark / light theme |
| `H` | Key guide |
| Hold `ESC` | Exit (stops the hotspot) |

On the Settings page: `F` / `X` pick a row, `Z` / `C` change it (or step a frequency by 12.5 kHz or an offset by 50 Hz),
`ENTER` types a value and `ENTER` again keeps it, `ESC` cancels typing or leaves the page.

## Settings

| Row | Notes |
| --- | --- |
| Callsign, DMR ID | Your callsign and 7-digit ID. |
| ESSID | None, or 01 to 99: the hotspot logs in as your ID plus these two digits. |
| RX / TX freq | In MHz. Simplex uses one frequency; Duplex needs a split and a duplex hat. |
| Mode | Simplex (slot 2 only) or Duplex (both slots). |
| Colour code | 0 to 15; your radio's channel must match. |
| Network | BrandMeister (2341, UK), TGIF, or Custom. Picking one fills in Server and Port; type any other master in Server. |
| Password | The master's hotspot password. Shown as stars. |
| Options | Sent to the master after login. Some masters (FreeDMR, for one) read static talkgroups from it. |
| Modem | Auto (the bridge if it is plugged in, else the first USB serial port) or a fixed port. |
| RX / TX offset, TX level | Hat calibration, as on Pi-Star. |

Files live in `~/.config/dmr-hotspot/`: `settings.conf`, and the `MMDVM-Host.ini` made from it each time the hotspot
starts. A `DMRIds.dat` placed there replaces the copy that ships with the app (used to show callsigns).

## How it works

`third_party/MMDVMHost` is MMDVMHost at the commit
[MMDVM-Host-P4](https://github.com/marrold/MMDVM-Host-P4) is built on, with Matthew's direct master login. The app
builds it as a library and runs it on a thread; its log lines and JSON events come straight back into the app instead
of going to an MQTT broker. [README-DMR-Hotspot.md](third_party/MMDVMHost/README-DMR-Hotspot.md) lists every change
made to the upstream files.

The package installs a udev rule so the app can open the bridge (and other MMDVM USB modems) without root.

## Building

```sh
cmake --preset linux-x86-64 && cmake --build build/linux-x86-64   # desktop simulator (or darwin-arm64)
cmake --workflow --preset cp0-cross-package                        # arm64 .deb in dist/
```

The simulator shows invented activity with `DMR_HOTSPOT_DEMO=1`. `DMR_HOTSPOT_DEBUG=1` also prints MMDVMHost's log on
stdout, which is handy when running the app from a terminal on the device.

**Ubuntu cross compilers.** Ubuntu's `aarch64-linux-gnu-g++` puts its own glibc headers ahead of the Cardputer
sysroot's and the build fails in `<mutex>`. Use GCC 14 and point the compiler at the sysroot's headers only:

```sh
S=$PWD/.cache/sdk_bsp-src   # the sysroot the cp0-cross preset downloads
export CFLAGS="-nostdinc -isystem /usr/lib/gcc-cross/aarch64-linux-gnu/14/include -isystem $S/usr/include/aarch64-linux-gnu -isystem $S/usr/include"
export CXXFLAGS="-nostdinc -nostdinc++ -isystem $S/usr/include/c++/14 -isystem $S/usr/include/aarch64-linux-gnu/c++/14 $CFLAGS"
cmake --workflow --preset cp0-cross-package
```

## Testing without hardware

`tools/test/` has a fake MMDVM modem on a pseudo-terminal and a fake DMR master on 127.0.0.1 that accepts any login
and sends two calls:

```sh
python3 tools/test/fake_modem.py /tmp/fakemodem &
g++ -std=c++17 -Ithird_party/MMDVMHost -DMMDVM_EMBEDDED -DUSE_DMR_DIRECT tools/test/fake_master.cpp \
    build/linux-x86-64/Debug/libmmdvmhost.a -lpthread -lutil -o /tmp/fake_master && /tmp/fake_master &
gcc -shared -fPIC tools/test/ioctl_shim.c -o /tmp/ioctl_shim.so -ldl   # a pty has no DTR/RTS
```

Then set Modem to `/tmp/fakemodem` and Server to `127.0.0.1` (in `~/.config/dmr-hotspot/settings.conf`) and run the
simulator with `LD_PRELOAD=/tmp/ioctl_shim.so`.

## Licence

GPL-2.0-or-later, because MMDVMHost is GPL (see `LICENSE`). The app's frame (screens, input, packaging) started from
M5Stack's CardputerZero template, which is MIT (`LICENSE-TEMPLATE-MIT`).

MMDVMHost is by Jonathan Naylor G4KLX and others. The direct master login is from Matthew's
[MMDVM-Host-P4](https://github.com/marrold/MMDVM-Host-P4).
