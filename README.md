# CardSpot

A DMR, P25 and POCSAG hotspot for the **Cardputer Zero**. It runs G4KLX's [MMDVMHost](https://github.com/g4klx/MMDVM-Host),
[P25Gateway](https://github.com/g4klx/P25Clients) and [DAPNETGateway](https://github.com/g4klx/DAPNETGateway) inside the
app. DMR logs straight in to a DMR master (BrandMeister, TGIF, or any Homebrew server); P25 links to P25 reflectors;
POCSAG transmits pages from [DAPNET](https://hampager.de). It works over WiFi or Ethernet. The modem is
an MMDVM_HS hat on an [ESP32-S3-BRIDGE](https://github.com/MrJoshMurray/ESP32-S3-BRIDGE) board, plugged into one of
the Cardputer's USB ports. You need an amateur radio licence to transmit.

The hotspot runs while the app is open and stops when you exit. Any of the modes can be on together; the hat switches to
whichever one is in use, and to the POCSAG frequency to send a page.

![Status](screenshot/cardspot-status.png) ![Settings](screenshot/cardspot-settings.png)

## First run

1. Put the hat on the bridge and plug the bridge's USB-C into the Cardputer.
2. Open the app and press `8` for Settings. Set your callsign, DMR ID, frequency, and your network's hotspot password
   (on BrandMeister that is the *Hotspot Security* password from SelfCare, not your login).
3. Press `ESC`. The settings are saved and the hotspot restarts with them.

The **Modem** and **Network** lights go green when the hat has answered and the master has accepted the login.

## The Status page

The call panel shows who is talking: their callsign, then their country (or UK nation, or Crown dependency) and its
flag, worked out from the callsign's prefix, with a portable prefix such as `F/` or `/EA8` taking priority. A caller
whose ID isn't in `DMRIds.dat` shows as a number, with no country. Below it are the talkgroup, slot or mode, and
whether the call came from the network or your radio, then the last few calls and pages heard. Network
transmissions under 2 seconds (kerchunks) are left out: they don't show, wake the screen or go in the list.

The icon next to the title shows which way audio is going:

| Icon | Meaning |
| --- | --- |
| Grey stop | The hotspot is stopped, or the modem or network is not up yet |
| Pause (white in dark mode) | Ready, nobody talking |
| Green play | Sending a network call to your radio |
| Red record | Your radio is transmitting to the hotspot |

If the bridge has an OLED, it shows each call as it starts (callsign, slot or mode, talkgroup, RF or Net) and each page
(RIC and text; DAPNET's own time and news pages are left out), as MMDVMHost's OLED would on a Pi. When idle it shows
the mode and frequency in use (such as `DMR 434.0000 MHz`) under the bridge's own lines.

## Keys

| Key | What it does |
| --- | --- |
| `4` `5` `6` | Status / Log / Info |
| `7` | Start or stop the hotspot |
| `8` | Settings |
| `F` / `X` | Scroll the log |
| `U` / `I` | Dark / light theme |
| `M` | Swap between DMR and P25, each on its own frequency, and restart the hotspot if it is running |
| `H` | Key guide |
| Hold `ESC` | Exit (stops the hotspot) |

On the Settings page: `F` / `X` pick a row, `Z` / `C` change it (or step a frequency by 12.5 kHz or an offset by 50 Hz),
`ENTER` types a value and `ENTER` again keeps it, `ESC` cancels typing or leaves the page.

## Settings

| Row | Notes |
| --- | --- |
| Callsign, DMR ID | Your callsign and 7-digit ID. |
| ESSID | None, or 01 to 99: the hotspot logs in as your ID plus these two digits. |
| DMR freq, DMR TX freq | In MHz. Simplex uses one frequency; Duplex adds DMR TX freq and needs a split and a duplex hat. POCSAG-only also runs here. |
| DMR RX / TX offset | Hat calibration for the DMR frequency, as on Pi-Star. |
| Mode | Simplex (slot 2 only) or Duplex (both slots). |
| Colour code | 0 to 15; your radio's channel must match. |
| Network | BrandMeister (2341, UK), TGIF, or Custom. Picking one fills in Server and Port; type any other master in Server. |
| Password | The master's hotspot password. Shown as stars. |
| Options | Sent to the master after login. Some masters (FreeDMR, for one) read static talkgroups from it. |
| Modem | Auto (the bridge if it is plugged in, else the first USB serial port) or a fixed port. |
| TX level | Hat transmit level, as on Pi-Star. |
| DMR, P25 | Each mode on or off. A mode's own rows are hidden while it is off. |
| P25 NAC | 3 hex digits (293 by default); your radio's must match. |
| P25 RX freq | Same as DMR freq by default. Set it to give P25 its own frequency, on another band if you like (VHF, say); blank goes back to the same. The hat has one frequency at a time, so DMR and P25 on different frequencies can't both be on: `M` swaps between them. |
| P25 TX freq, P25 RX / TX offset | Shown once P25 has its own frequency: its TX frequency (duplex only) and the hat calibration for it, which often differs between bands. |
| P25 talkgroup | A reflector to stay linked to. None: transmit on a talkgroup from your radio and the gateway links to it. `ENTER` lists the downloaded reflectors: `F` / `X` move, `Z` / `C` page, digits jump to a number, `ENTER` picks. |
| POCSAG | On or off. |
| POCSAG freq | The paging frequency, 439.9875 MHz by default (DAPNET's in Europe). |
| DAPNET key | The auth key of your transmitter on DAPNET. Shown as stars. |
| Dim screen | Off, 5 sec, 15 sec, 30 sec or 1 min: dims the backlight after that long with no key presses, calls or pages. A key press or a call brings it back (the key that wakes it does nothing else). Changing only this doesn't restart the hotspot. |

## POCSAG and DAPNET

CardSpot sends pages for [DAPNET](https://hampager.de) as a transmitter. Register the hotspot as a transmitter on
DAPNET under your callsign, then put the auth key DAPNET gives you in Settings. DAPNET sends the pages and the time
slots the hotspot may use; the hat sends each page on the POCSAG frequency and goes back to listening. Check that your
licence allows paging transmissions on that frequency.

Sent pages appear in the last-heard list as **Page** with their text, and the Info page shows whether the gateway is
logged in and how many pages it has sent.

## P25 reflectors

P25Gateway needs a list of reflectors. CardSpot downloads it from [DVRef](https://dvref.com/docs/api-guide/) when P25 is
on, and keeps it in `~/.config/cardspot/`:

- **`P25Hosts.json`**: DVRef's public P25 reflector list, fetched when the hotspot starts, at most once a day. DVRef
  allows each address one anonymous fetch every six hours and asks who is fetching, so CardSpot sends your callsign
  (set it first) and this project's page as the contact. After a failed fetch it waits six hours, or as long as DVRef
  says; `P25Hosts.json.next` holds the time of the next try (delete it to try sooner). A failed fetch keeps the last
  list. The data is DVRef's, under CC BY 4.0. The gateway re-reads the file every hour.
- **`P25HostsPrivate.txt`**: one reflector per line, `talkgroup address port`, for example `10200 p25.example.org 41000`.
  CardSpot creates it the first time, with a short note at the top.

The Info page shows the linked talkgroup and how many reflectors the gateway loaded.

Files live in `~/.config/cardspot/`: `settings.conf`, and the `MMDVM-Host.ini` made from it each time the hotspot
starts. `DMRIds.dat`, the ID-to-callsign list used to show who is talking on DMR and P25, starts as a copy of the
one that ships with the app. While the hotspot runs, CardSpot refreshes it from
[Pi-Star's daily copy](https://www.pistar.uk/downloads/DMRIds.dat) of the RadioID database, at most once a day (six
hours after a failed try), and keeps the old list if a download fails or looks wrong. The Log page says how many IDs
are in use. MMDVMHost and P25Gateway pick up a new list on the next restart (M, or saving settings) or within a day.

## How it works

`third_party/MMDVMHost` is MMDVMHost at upstream commit `deb5efe`, with Matthew's direct master login added.
`third_party/P25Gateway` is P25Gateway at `0e549af`. The app builds each as a library and runs it on its own thread;
their log lines and JSON events come straight back into the app instead of going to an MQTT broker. Every class in
P25Gateway gets a `p25gw_` prefix at compile time, so its `CConf`, `CLog` and so on cannot clash with MMDVMHost's.
[MMDVMHost changes](third_party/MMDVMHost/README-CardSpot.md) and
[P25Gateway changes](third_party/P25Gateway/README-CardSpot.md) and
[DAPNETGateway changes](third_party/DAPNETGateway/README-CardSpot.md) list every edit made to upstream files.
DAPNETGateway (`dapgw_`) is built the same way as P25Gateway.

The package installs a udev rule so the app can open the bridge (and other MMDVM USB modems) without root.

## Building

```sh
cmake --preset linux-x86-64 && cmake --build build/linux-x86-64   # desktop simulator (or darwin-arm64)
cmake --workflow --preset cp0-cross-package                        # arm64 .deb in dist/
```

The simulator shows invented activity with `CARDSPOT_DEMO=1`. `CARDSPOT_DEBUG=1` also prints MMDVMHost's log on
stdout, which is handy when running the app from a terminal on the device.

**Ubuntu cross compilers.** Ubuntu's `aarch64-linux-gnu-g++` puts its own glibc headers ahead of the Cardputer
sysroot's and the build fails in `<mutex>`. Use GCC 14 and point the compiler at the sysroot's headers only:

```sh
S=$PWD/.cache/sdk_bsp-src   # the sysroot the cp0-cross preset downloads
export CFLAGS="-nostdinc -isystem /usr/lib/gcc-cross/aarch64-linux-gnu/14/include -isystem $S/usr/include/aarch64-linux-gnu -isystem $S/usr/include"
export CXXFLAGS="-nostdinc -nostdinc++ -isystem $S/usr/include/c++/14 -isystem $S/usr/include/aarch64-linux-gnu/c++/14 $CFLAGS"
cmake --workflow --preset cp0-cross-package
```

**GitHub Actions.** Every push builds the arm64 .deb on GitHub's runners with the steps above
([build-deb.yml](.github/workflows/build-deb.yml)). Download it from the run's *Artifacts* section.

## Testing without hardware

`tools/test/` has a fake MMDVM modem on a pseudo-terminal, a fake DMR master on 127.0.0.1 that accepts any login and
sends two calls, and a fake P25 reflector (`fake_p25_reflector.py`, 127.0.0.1:41000) that answers the gateway's polls
and sends one call, and a fake DAPNET core (`fake_dapnet.py`, 127.0.0.1:43434) that accepts any login and sends one
page:

```sh
python3 tools/test/fake_modem.py /tmp/fakemodem &
g++ -std=c++17 -Ithird_party/MMDVMHost -DMMDVM_EMBEDDED -DUSE_DMR_DIRECT tools/test/fake_master.cpp \
    build/linux-x86-64/Debug/libmmdvmhost.a -lpthread -lutil -o /tmp/fake_master && /tmp/fake_master &
gcc -shared -fPIC tools/test/ioctl_shim.c -o /tmp/ioctl_shim.so -ldl   # a pty has no DTR/RTS
```

Then set Modem to `/tmp/fakemodem` and Server to `127.0.0.1` (in `~/.config/cardspot/settings.conf`) and run the
simulator with `LD_PRELOAD=/tmp/ioctl_shim.so`. For P25, run `python3 tools/test/fake_p25_reflector.py &`, add
`10200 127.0.0.1 41000` to `P25HostsPrivate.txt` and set the P25 talkgroup to 10200. For POCSAG, run
`python3 tools/test/fake_dapnet.py &` and set `dapnet_server=127.0.0.1` in `settings.conf`.

## Licence

GPL-2.0-or-later, because MMDVMHost is GPL (see `LICENSE`). The app's frame (screens, input, packaging) started from
M5Stack's CardputerZero template, which is MIT (`LICENSE-TEMPLATE-MIT`).

MMDVMHost, P25Gateway and DAPNETGateway are by Jonathan Naylor G4KLX and others. The direct master login (`DMRDirectNetwork`) is
Matthew's. The P25 voice prompts are from P25Clients.

The flags are from [flag-icons](https://github.com/lipis/flag-icons) (MIT, `assets/images/flags/LICENSE.txt`). The
caller's country comes from their callsign prefix (`tools/flags/prefixes.py`; run `tools/flags/gen.py` after editing).
