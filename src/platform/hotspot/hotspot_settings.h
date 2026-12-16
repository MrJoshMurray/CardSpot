/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <cstdint>
#include <string>

namespace hotspot {

// Everything the user sets on the Settings page. Saved as key=value lines in the per-user config directory and
// turned into an MMDVM-Host.ini each time the hotspot starts.
struct Settings {
    std::string callsign;
    uint32_t dmr_id{0};          // 7 digits (6 for a repeater ID)
    int essid{0};                 // 0 = none, 1..99 appended to the ID as two digits
    uint32_t rx_frequency_hz{430000000};
    uint32_t tx_frequency_hz{430000000};
    bool duplex{false};
    int color_code{1};
    std::string network{"BrandMeister"};   // a preset name, or "Custom"
    std::string server{"2341.master.brandmeister.network"};
    uint16_t port{62031};
    std::string password;
    std::string options;
    std::string modem_port{"auto"};        // "auto" or a device path
    int rx_offset_hz{0};
    int tx_offset_hz{0};
    int tx_level{50};
    bool dmr_enabled{true};
    bool p25_enabled{false};
    int p25_nac{0x293};          // 12 bits, shown in hex
    uint32_t p25_talkgroup{0};   // the gateway's static talkgroup; 0 = none (link from the radio instead)
    bool pocsag_enabled{false};
    uint32_t pocsag_frequency_hz{439987500};   // the usual DAPNET frequency in Europe
    std::string dapnet_auth_key;               // from your DAPNET transmitter entry
    std::string dapnet_server{"dapnet.afu.rwth-aachen.de"};
    uint16_t dapnet_port{43434};
};

// Where P25Gateway finds what it needs.
struct P25Files {
    std::string hosts_json;      // P25Hosts.json (may be an empty list)
    std::string private_hosts;   // "TG address port" lines
    std::string audio_dir;       // the voice prompts
    std::string id_file;         // DMRIds.dat
};

bool load_settings(const std::string& path, Settings& settings, std::string& error);
bool save_settings(const std::string& path, const Settings& settings, std::string& error);

// Empty when the hotspot can start; otherwise a short reason to show the user.
std::string validate(const Settings& settings);

// The ID the hotspot logs in with: the DMR ID, plus the ESSID as two more digits when one is set.
uint32_t login_id(const Settings& settings);

// Writes P25Gateway.ini for these settings.
bool write_p25_gateway_ini(const std::string& path, const Settings& settings, const P25Files& files, std::string& error);

// Writes DAPNETGateway.ini for these settings.
bool write_dapnet_gateway_ini(const std::string& path, const Settings& settings, std::string& error);

// Writes MMDVM-Host.ini (DMR, P25 and POCSAG as switched on) for these settings.
bool write_ini(const std::string& path, const Settings& settings, const std::string& modem_port,
               const std::string& id_file, std::string& error);

} // namespace hotspot
