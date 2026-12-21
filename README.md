# CardSpot

A DMR, P25 and POCSAG hotspot for the **Cardputer Zero**. CardSpot turns your Cardputer into a pocket digital voice
hotspot: your handheld talks to the hat over the air, and CardSpot links it to the networks over Wi-Fi or Ethernet.

- **DMR** logs straight in to a DMR master: BrandMeister, TGIF, or any Homebrew server.
- **P25** links to P25 reflectors.
- **POCSAG** sends pages from [DAPNET](https://hampager.de) as a registered transmitter.

It runs G4KLX's [MMDVMHost](https://github.com/g4klx/MMDVM-Host), [P25Gateway](https://github.com/g4klx/P25Clients) and
[DAPNETGateway](https://github.com/g4klx/DAPNETGateway) inside the app, so there is nothing else to install or set up.
The hotspot runs while the app is open and stops when you exit. It also runs on a Linux or Mac desktop: see
[On a Linux or Mac desktop](#on-a-linux-or-mac-desktop).

You need a valid amateur radio licence to transmit!

![Status](screenshot/cardspot-status.png) ![Settings](screenshot/cardspot-settings.png)
![Log](screenshot/cardspot-log.png) ![Info](screenshot/cardspot-info.png)
![Status, light theme](screenshot/cardspot-status-light.png) ![Settings, light theme](screenshot/cardspot-settings-light.png)

## What you need

- A **Cardputer Zero**, on Wi-Fi or Ethernet.
- An **MMDVM_HS hat** (simplex or duplex) on an [ESP32-S3-BRIDGE](https://github.com/marrold/ESP32-S3-BRIDGE)
  board, plugged into one of the Cardputer's USB ports. The Cardputer can't transmit or receive on its own.
- A **DMR or P25 radio** for voice, and a **pager** if you want to see DAPNET pages arrive.
- For DMR, a **DMR ID** from [RadioID.net](https://radioid.net) and, on BrandMeister, a *Hotspot Security* password
  set in SelfCare.
- For POCSAG, a **transmitter registered on DAPNET** under your callsign, and its auth key.

### Tested with

- M5Stack Cardputer Zero
- ESP32-S3 SuperMini running the [ESP32-S3-BRIDGE](https://github.com/marrold/ESP32-S3-BRIDGE) firmware, on an
  [mmdvm_hs_hat_bluetooth](https://github.com/marrold/mmdvm_hs_hat_bluetooth) carrier board
- [BI7JTA duplex MMDVM_HS hat](https://www.bi7jta.org/shop/duplex-mini-hotspot-board-with-ceramic-antenna-84#attr=174,121),
  Ver 2.0 (with OLED), run as a simplex hotspot
- DMR on 70 cm with BrandMeister, P25 on 2 m, and POCSAG on 439.9875 MHz with DAPNET

Other MMDVM_HS hats should work, but haven't been tried.

A 3D-printable case for this stack, which clips onto the back of the Cardputer Zero with two LEGO Technic pins, is in
[CardSpot-Case](https://github.com/MrJoshMurray/CardSpot-Case).

The package installs a udev rule so CardSpot can open the bridge (and other MMDVM USB modems) without root.

## Install

From the Cardputer Zero AppStore: search for **CardSpot**, or type the share code **`CSPT`**.

Or build it yourself (see [Building](#building)), or download the arm64 .deb from the *Artifacts* section of the latest
[GitHub Actions run](https://github.com/MrJoshMurray/CardSpot/actions), copy it to the Cardputer and run
`sudo apt install ./cardspot_*.deb`.

## First run

1. Put the hat on the bridge and plug the bridge's USB-C into the Cardputer.
2. Open CardSpot and press `8` for Settings. `F` / `X` pick a row, `ENTER` types a value and `ENTER` again keeps it.
3. Fill in:
   - **Callsign** and **DMR ID** (your 7-digit ID). P25 uses your DMR ID too.
   - **DMR freq**: the frequency your radio's hotspot channel uses. Pick a simplex frequency your licence and the local
     band plan allow for digital hotspots, away from repeaters and satellites.
   - **Network** and **Password**: pick BrandMeister or TGIF (or Custom and type a Server) and enter the master's
     hotspot password. On BrandMeister that is the *Hotspot Security* password from SelfCare, not your login.
   - **P25** on, if you want it. **P25 RX freq** gives P25 its own frequency, on another band if you like; leave it
     blank to share the DMR frequency. Set **P25 NAC** to match your radio (293 by default).
   - **POCSAG** on, with the **POCSAG freq** (439.9875 MHz, DAPNET's in Europe, by default) and your **DAPNET key**.
   - **DMR RX / TX offset** (and the P25 ones) if your hat needs calibrating, as on Pi-Star.
4. Press `ESC`. The settings are saved and the hotspot starts with them.

The **Modem** light goes green when the hat answers, and **Network** when the master accepts your login. Key up on
your radio, on the same frequency and colour code (or NAC), and your callsign should appear on the screen.

Press `H` any time for a key guide.

## Modes

Any of the modes can be on together. The hat listens on one frequency at a time: DMR and P25 can share a frequency, and
the hat switches to whichever one it hears. If you give P25 its own frequency, press `M` to swap between DMR and P25.
POCSAG has its own frequency, and the hat hops to it to send a page and then goes back to listening.

### DMR

CardSpot logs in to the master directly, with no DMRGateway. Simplex uses slot 2 only; Duplex uses both slots and needs
a duplex hat and a split (DMR freq and DMR TX freq). Set talkgroups the usual way: from your radio, or as statics in
BrandMeister SelfCare. Some masters (FreeDMR, for one) read static talkgroups from **Options** instead. **ESSID** (01
to 99) lets you run more than one hotspot on the same DMR ID.

### P25

P25Gateway links your radio to a P25 reflector. Set **P25 talkgroup** to stay linked to one (`ENTER` lists the
downloaded reflectors), or leave it at None and transmit on a talkgroup from your radio: the gateway links to it.

The reflector list comes from [DVRef](https://dvref.com/docs/api-guide/), fetched when the hotspot starts, at most once a
day. DVRef asks who is fetching, so CardSpot sends your callsign (set it first) and this project's page as the contact.
To add reflectors of your own, put one per line, `talkgroup address port`, in `~/.config/cardspot/P25HostsPrivate.txt`,
for example `10200 p25.example.org 41000`.

### POCSAG and DAPNET

CardSpot sends pages for [DAPNET](https://hampager.de) as a transmitter. Register the hotspot as a transmitter on
DAPNET under your callsign, then put the auth key DAPNET gives you in Settings. DAPNET sends the pages and the time
slots the hotspot may use, and the hat sends each page on the POCSAG frequency. Check that your licence allows paging
transmissions on that frequency.

Pages appear in the last-heard list as **Page** with their text, and the Info page shows whether the gateway is logged
in and how many pages it has sent. DAPNET's own time and news pages are sent but not shown.

## The Status page

The call panel shows who is talking: their callsign, their country (or UK nation, or Crown dependency) and its flag,
worked out from the callsign's prefix, then their first name (from the ID list, when it has one), the talkgroup, slot
or mode, and whether the call came from the network or your radio. Below it are the last few calls and pages heard,
with the caller's name. A caller whose ID isn't in the ID list shows as a number.

Network calls under 2 seconds (someone keying up to test) aren't shown and don't wake the screen. The Log page and the
OLED still show them.

The icon next to the title shows which way audio is going:

| Icon | Meaning |
| --- | --- |
| Grey stop | The hotspot is stopped, or the modem or network is not up yet |
| Pause | Ready, nobody talking |
| Green play | Sending a network call to your radio |
| Red record | Your radio is transmitting to the hotspot |

If the bridge has an OLED, it shows each call as it starts (callsign, slot or mode, talkgroup, RF or Net) and each page,
as MMDVMHost's OLED would on a Pi. When idle it shows the mode and frequency in use, such as `DMR 434.0000 MHz`.

## Keys

| Key | What it does |
| --- | --- |
| `4` `5` `6` | Status / Log / Info |
| `7` | Start or stop the hotspot |
| `8` | Settings |
| `M` | Swap between DMR and P25, each on its own frequency, and restart the hotspot if it is running |
| `F` / `X` | Scroll the log |
| `U` / `I` | Dark / light theme |
| `H` | Key guide |
| Hold `ESC` | Exit (stops the hotspot) |

On the Settings page: `F` / `X` pick a row, `Z` / `C` change it (or step a frequency by 12.5 kHz or an offset by 50 Hz),
`ENTER` types a value and `ENTER` again keeps it, `ESC` cancels typing or saves and leaves the page.

## Settings

A mode's own rows are hidden while it is off.

| Row | Notes |
| --- | --- |
| Callsign, DMR ID | Your callsign and 7-digit ID. |
| ESSID | None, or 01 to 99: the hotspot logs in as your ID plus these two digits. |
| DMR freq, DMR TX freq | In MHz. Simplex uses one frequency; Duplex adds DMR TX freq and needs a split and a duplex hat. |
| Mode | Simplex (slot 2 only) or Duplex (both slots). |
| Colour code | 0 to 15; your radio's channel must match. |
| Network | BrandMeister (2341, UK), TGIF, or Custom. Picking one fills in Server and Port; type any other master in Server. |
| Password | The master's hotspot password. Shown as stars. |
| Options | Sent to the master after login. Some masters (FreeDMR, for one) read static talkgroups from it. |
| Normalise gain | Off or On (experimental): evens out quiet and booming DMR callers from the network. It changes only the gain field in each voice frame, so nothing is decoded or re-encoded, and it remembers each caller's level for their next over. Changing it doesn't restart the hotspot. |
| Modem | Auto (the bridge if it is plugged in, else the first USB serial port) or a fixed port. |
| DMR RX / TX offset | Hat calibration for the DMR frequency, as on Pi-Star. |
| TX level | Hat transmit level, as on Pi-Star. |
| OLED | As set on bridge (the default: CardSpot leaves it alone), Normal, or Upside down for a hat mounted the other way up. Sent to the ESP32-S3 bridge each time the hotspot starts (needs bridge firmware with the `rotate` setting; older firmware ignores it). |
| DMR, P25 | Each mode on or off. |
| P25 NAC | 3 hex digits (293 by default); your radio's must match. |
| P25 talkgroup | A reflector to stay linked to, or None. `ENTER` lists the downloaded reflectors: `F` / `X` move, `Z` / `C` page, digits jump to a number, `ENTER` picks. |
| POCSAG | On or off. |
| POCSAG freq | The paging frequency, 439.9875 MHz by default (DAPNET's in Europe). |
| DAPNET key | The auth key of your transmitter on DAPNET. Shown as stars. |
| P25 RX freq | Blank (the same as DMR freq) or P25's own frequency. DMR and P25 on different frequencies can't both be on at once: `M` swaps between them. |
| P25 TX freq, P25 RX / TX offset | Shown once P25 has its own frequency: its TX frequency (duplex only) and the hat calibration for it, which often differs between bands. |
| Dim screen | Off, 5 sec, 15 sec, 30 sec or 1 min: dims the backlight after that long with no key presses, calls or pages. A key press or a call brings it back (the key that wakes it does nothing else). Changing only this doesn't restart the hotspot. |

## Normalise gain

DMR callers can be wildly different in loudness, depending on their radio and mic. Normalise gain (in Settings, off by
default) evens them out. DMR voice is AMBE+2, a vocoder that sends a description of the speech every 20 ms rather than
the audio itself, and part of that description is a 5-bit gain number: one step of the level it sets is about 6 dB at
the radio's speaker.

The hotspot already unpacks every frame to correct bit errors (Golay FEC) before transmitting it. CardSpot adds one
step while each frame is unpacked: it reads the gain number to measure how loud each caller is, then rewrites it to pull
everyone towards a common level. Loud stations come down by up to 36 dB and quiet ones go up by up to 12 dB. The change
is eased in over about half a second so you don't hear a jump. It then puts the FEC back and sends the frame on as
normal.

Nothing is decoded to audio, so there's no vocoder chip, no licence issue and no loss of quality. Any DMR radio plays
the result normally, the processing load on a Pi is negligible, and it remembers each DMR ID so a repeat caller starts
at the right level.

It only levels audio from the network to your radio, and very short overs (under a second) can end before the level
has settled. Each over's measured level and the gain applied are written to `hotspot.log`.

The full technical paper, with the maths, code and on-air results, is in
[docs/normalise-gain](docs/normalise-gain/README.md) ([PDF](docs/normalise-gain/dmr-levelling-paper.pdf)).

## Files

Everything lives in `~/.config/cardspot/`:

- **`settings.conf`**: your settings. `MMDVM-Host.ini` is made from it each time the hotspot starts.
- **`DMRIds.dat`**: the ID-to-callsign list used to show who is talking on DMR and P25. It starts as a copy of the one
  that ships with the app, and while the hotspot runs CardSpot refreshes it from
  [Pi-Star's daily copy](https://www.pistar.uk/downloads/DMRIds.dat) of the RadioID database, at most once a day. It
  keeps the old list if a download fails or looks wrong. The Log page says how many IDs are in use.
- **`P25Hosts.json`**: DVRef's public P25 reflector list (CC BY 4.0). After a failed fetch CardSpot waits six hours, or
  as long as DVRef says; `P25Hosts.json.next` holds the time of the next try (delete it to try sooner).
- **`P25HostsPrivate.txt`**: your own P25 reflectors, created the first time with a short note at the top.
- **`hotspot.log`**: every line from the Log page, with the date, so calls can be looked back on. At 1 MB it moves to
  `hotspot.log.1` and a new one starts.

## On a Linux or Mac desktop

CardSpot also runs as an ordinary desktop app on Linux and macOS, with the hat and bridge (or any MMDVM modem that shows up as a
USB serial port) plugged into the computer. It runs the same hotspot code as the Cardputer, with a normal window,
menus and a Preferences dialog in place of the Cardputer's screen and keys. A macOS version is on the way.

![CardSpot on a Linux desktop](screenshot/cardspot-desktop.png)

**Install.** Every push builds an amd64 .deb for Ubuntu 24.04 or later, Kubuntu and Debian
([build-desktop.yml](.github/workflows/build-desktop.yml)); download it from the run's *Artifacts* section and
install it with `sudo apt install ./cardspot-desktop_*.deb`. It adds CardSpot to the applications menu and installs
the same udev rule as the Cardputer package, so the modem opens without root. Then open **Edit → Preferences**,
fill in the Station and DMR tabs, and the hotspot starts.

**Mac.** The same workflow builds `CardSpot-0.1.0-arm64.dmg` for Apple Silicon Macs (M1 or later) on macOS 13 or later.
Open it and drag CardSpot to Applications. It is not notarised by Apple, so the first time macOS refuses to open
it: go to **System Settings → Privacy & Security**, scroll down and click **Open Anyway** beside CardSpot. (Before
macOS 15, right-clicking CardSpot and choosing **Open** does the same.) The first time the bridge is plugged in, a Mac laptop asks
whether to allow the accessory to connect: click **Allow**. The modem shows up as `/dev/cu.usbmodem…`, which
Automatic finds; settings live in
`~/Library/Application Support/CardSpot`. The shortcuts below use Cmd in place of Ctrl, except
that switching mode is Cmd+Shift+M (Cmd+M minimises the window).

**Bluetooth.** Marrold's bridge also offers the modem over Bluetooth LE, so the hotspot needn't be plugged in. In
**Preferences → Modem**, click **Bluetooth…**, pick `ESP32-S3-BRIDGE-xxxx` from the list and click **Use**. The first time,
CardSpot pairs with it using passkey `123456` and asks you for the passkey if the bridge has a different one (on a
Mac, macOS shows its own passkey dialog instead). The bridge only takes one computer at a time. It then appears in the
Port list as *Bluetooth: ESP32-S3-BRIDGE-xxxx*, and CardSpot reconnects by itself if the link drops. On Linux this
needs BlueZ (the `bluez` package, which desktops install anyway); a Mac asks once whether CardSpot may use Bluetooth.

**Settings.** The desktop app keeps its files in `~/.config/cardspot`, laid out exactly as on the Cardputer (see
[Files](#files)), so a `settings.conf` copied from the Cardputer works unchanged.

| Shortcut | Does |
| --- | --- |
| Ctrl+R | Start or stop the hotspot |
| Ctrl+M | Switch between DMR and P25 |
| Ctrl+, | Preferences |
| Ctrl+1, Ctrl+2, Ctrl+3 | Last Heard, Pages, Log |
| F1 | This README |
| Ctrl+Q | Quit |

**Build it yourself.** You need Qt 6.4 or later, CMake and a C++17 compiler:

```sh
sudo apt install qt6-base-dev qt6-connectivity-dev libgl-dev nlohmann-json3-dev cmake ninja-build g++
cmake -S desktop -B build/desktop -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/desktop
./build/desktop/cardspot-desktop          # --demo shows invented activity
```

## How it works

`third_party/MMDVMHost` is MMDVMHost at upstream commit `deb5efe`, with Marrold's direct master login added.
`third_party/P25Gateway` is P25Gateway at `0e549af`. The app builds each as a library and runs it on its own thread;
their log lines and JSON events come straight back into the app instead of going to an MQTT broker. Every class in
P25Gateway gets a `p25gw_` prefix at compile time, so its `CConf`, `CLog` and so on cannot clash with MMDVMHost's.
DAPNETGateway (`dapgw_`) is built the same way. [MMDVMHost changes](third_party/MMDVMHost/README-CardSpot.md),
[P25Gateway changes](third_party/P25Gateway/README-CardSpot.md) and
[DAPNETGateway changes](third_party/DAPNETGateway/README-CardSpot.md) list every edit made to upstream files.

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
sends two calls, a fake P25 reflector (`fake_p25_reflector.py`, 127.0.0.1:41000) that answers the gateway's polls and
sends one call, and a fake DAPNET core (`fake_dapnet.py`, 127.0.0.1:43434) that accepts any login and sends one page:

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

MMDVMHost, P25Gateway and DAPNETGateway are by Jonathan Naylor G4KLX and others. The direct master login
(`DMRDirectNetwork`) is Marrold's. The P25 voice prompts are from P25Clients.

The flags are from [flag-icons](https://github.com/lipis/flag-icons) (MIT, `assets/images/flags/LICENSE.txt`). The
caller's country comes from their callsign prefix (`tools/flags/prefixes.py`; run `tools/flags/gen.py` after editing).
