# MMDVMHost in CardSpot

This folder is G4KLX's [MMDVM-Host](https://github.com/g4klx/MMDVM-Host) at commit
`deb5efe6112863854f7fe7d5f94792d532feea35` ("Merge pull request #900", 05-Nov-2026). `DMRDirectNetwork.cpp/.h`
are Marrold's reinstated direct login to a DMR master.

The app builds it as a library and runs `CMMDVMHost::run()` on a thread. Every change to the upstream files is small
and marked with a `CardSpot` comment. `git log -- third_party/MMDVMHost` shows them as their own commit after the
untouched import.

| File | Change |
|---|---|
| `Defines.h` | Only `USE_DMR`, `USE_P25` and `USE_POCSAG` are defined. The CMake build leaves the other modes' sources out. |
| `MMDVM-Host.cpp` | With `MMDVM_EMBEDDED`: no `main()` or signal handlers; `m_killed` is atomic with `MMDVMHostRequestStop()` / `MMDVMHostResetStop()`; `createDMRNetwork()` asks the app for the network (`MMDVMHostCreateDMRNetwork()`, which makes a `CDMRDirectNetwork`).; `createModem()` first asks the app for a port of its own (`MMDVMHostCreateModemPort()`: the desktop app's Bluetooth LE link). |
| `Log.cpp` | A fatal log line stops the host thread instead of calling `exit()`. |
| `MQTTConnection.h/.cpp` | Replaced: the same class, but `publish()` hands each log line and JSON event to the app. No broker, no libmosquitto. |
| `Modem.cpp` | `setTXInhibit()` only touches the queues of modes that are built (upstream does not compile without every mode). |
| `DMRNetwork.h` | Virtual methods and protected members so `CDMRDirectNetwork` can extend it (Marrold's change). |
| `DMRDirectNetwork.cpp` | Logs in as soon as the network opens, instead of after the first 10 s retry interval. |
| `GitVersion.h` | Added: the upstream commit, which the Makefile would normally generate. |
| `DMRVoiceLeveller.h/.cpp` | Added: Normalise gain. Re-picks the AMBE+2 gain index of each network voice frame so callers come out at a similar level, then re-applies the FEC. |
| `AMBESpectrum.h/.cpp`, `AMBE2450Tables.h` | Added: reads the spectral shape of AMBE+2 frames (parameter decode after mbelib, ISC licence) to estimate loudness for the Normalise gain log. No audio is decoded. |
| `DMRSlot.h/.cpp` | Runs each network voice burst through the leveller after `regenerateDMR()`, and logs each caller's level and gain at the end of an over. |

`../compat/mbedtls/sha256.h` stands in for the one mbedTLS call `DMRDirectNetwork.cpp` makes.

Licence: GPL-2.0-or-later (`LICENCE`).
