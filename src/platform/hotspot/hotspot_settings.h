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
};

bool load_settings(const std::string& path, Settings& settings, std::string& error);
bool save_settings(const std::string& path, const Settings& settings, std::string& error);

// Empty when the hotspot can start; otherwise a short reason to show the user.
std::string validate(const Settings& settings);

// The ID the hotspot logs in with: the DMR ID, plus the ESSID as two more digits when one is set.
uint32_t login_id(const Settings& settings);

// Writes a DMR-only MMDVM-Host.ini for these settings.
bool write_ini(const std::string& path, const Settings& settings, const std::string& modem_port,
               const std::string& id_file, std::string& error);

} // namespace hotspot
