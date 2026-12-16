/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "hotspot/hotspot_settings.h"

#include <string>
#include <utility>
#include <vector>

namespace model {

// The Settings page: a list of rows over a working copy of the hotspot settings. Cycle rows change with
// left/right; text and number rows are typed after ENTER.
class SettingsForm {
public:
    enum Row {
        Callsign = 0,
        DmrId,
        Essid,
        RxFrequency,
        TxFrequency,
        Duplex,
        ColorCode,
        Network,
        Server,
        Port,
        Password,
        Options,
        Modem,
        RxOffset,
        TxOffset,
        TxLevel,
        DmrEnabled,
        P25Enabled,
        P25Nac,
        P25Talkgroup,
        PocsagEnabled,
        PocsagFrequency,
        DapnetKey,
        RowCount,
    };

    // The rows shown, in order: those for a mode that is off (and TX freq on simplex) are left out.
    std::vector<int> rows() const;

    // Starts editing a copy of these settings. modems: (path, label) pairs for the Modem row.
    void open(const hotspot::Settings& settings, std::vector<std::pair<std::string, std::string>> modems);

    const hotspot::Settings& settings() const { return settings_; }
    bool changed() const { return changed_; }

    int selected() const { return selected_; }   // a Row
    int selected_index() const;                   // its place in rows()
    void select(int direction);

    // Left/right: steps a cycle or number row. Returns false if the row has no steps.
    bool adjust(int direction);

    bool editing() const { return editing_; }
    // ENTER on a text or number row. Returns false for cycle rows.
    bool begin_edit();
    void type(char c);
    void backspace();
    // Returns an error to show, or "" when the value was accepted (or editing was not active).
    std::string commit_edit();
    void cancel_edit();

    const char* title(int row) const;
    std::string value(int row) const;
    // A key hint for the bottom of the page.
    const char* hint() const;

private:
    bool is_text_row(int row) const;
    std::string raw_value(int row) const;

    hotspot::Settings settings_;
    std::vector<std::pair<std::string, std::string>> modems_;
    int selected_ = 0;
    bool editing_ = false;
    bool changed_ = false;
    std::string buffer_;
};

struct NetworkPreset {
    const char* name;
    const char* server;
    unsigned short port;
};

// "Custom" is last and keeps whatever server and port are typed.
const std::vector<NetworkPreset>& network_presets();

// "430.0125" (MHz) to Hz; 0 if it is not a frequency.
unsigned int parse_mhz(const std::string& text);
std::string format_mhz(unsigned int hz);

} // namespace model
