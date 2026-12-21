/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "subjects.h"
#include "base_model.h"
#include "hotspot/hotspot_engine.h"

#include "lvgl.h"

#include <array>
#include <string>

namespace viewmodel {

// What colour the call panel's edge shows.
enum class CallTone {
    Idle = 0,      // listening
    Network = 1,   // a station on the network is talking (the hotspot transmits)
    Rf = 2,        // your radio is talking to the hotspot
    Problem = 3,   // not working: see the text
};

class BaseViewModel {
public:
    static constexpr int kHeardRows = 3;
    static constexpr int kInfoRows = 7;
    static constexpr int kSettingRows = 6;
    static constexpr int kLogLines = 9;

    BaseViewModel();
    ~BaseViewModel();

    BaseViewModel(const BaseViewModel&) = delete;
    BaseViewModel& operator=(const BaseViewModel&) = delete;

    lv_subject_t* title_subject() { return title_subject_.native(); }
    lv_subject_t* dark_mode_subject() { return dark_mode_subject_.native(); }
    lv_subject_t* current_page_subject() { return current_page_subject_.native(); }
    lv_subject_t* quit_requested_subject() { return quit_requested_subject_.native(); }
    lv_subject_t* running_subject() { return running_subject_.native(); }
    // 0 down, 1 ready, 2 a network call going out to your radio, 3 your radio transmitting (the title bar's link icon)
    lv_subject_t* link_state_subject() { return link_state_subject_.native(); }

    // Status page
    // Status dots: 0 grey (off), 1 amber (busy), 2 green (good), 3 red (problem)
    lv_subject_t* modem_dot_subject() { return modem_dot_subject_.native(); }
    lv_subject_t* net_dot_subject() { return net_dot_subject_.native(); }
    lv_subject_t* slot_chip_subject() { return slot_chip_subject_.native(); }
    lv_subject_t* call_main_subject() { return call_main_subject_.native(); }
    lv_subject_t* call_sub_subject() { return call_sub_subject_.native(); }
    lv_subject_t* call_time_subject() { return call_time_subject_.native(); }
    // The caller's country from their callsign prefix, and its flag (a file under images/flags); empty if unknown.
    lv_subject_t* call_country_subject() { return call_country_subject_.native(); }
    lv_subject_t* call_flag_subject() { return call_flag_subject_.native(); }
    lv_subject_t* call_tone_subject() { return call_tone_subject_.native(); }
    lv_subject_t* heard_src_subject(int row) { return heard_src_subjects_[row].native(); }
    lv_subject_t* heard_info_subject(int row) { return heard_info_subjects_[row].native(); }
    lv_subject_t* heard_when_subject(int row) { return heard_when_subjects_[row].native(); }
    // The caller's flag (a file under images/flags), or "".
    lv_subject_t* heard_flag_subject(int row) { return heard_flag_subjects_[row].native(); }
    lv_subject_t* heard_empty_subject() { return heard_empty_subject_.native(); }

    // Log and Info pages
    lv_subject_t* log_subject() { return log_subject_.native(); }
    lv_subject_t* info_title_subject(int row) { return info_title_subjects_[row].native(); }
    lv_subject_t* info_value_subject(int row) { return info_value_subjects_[row].native(); }

    // Settings page
    lv_subject_t* setting_title_subject(int row) { return setting_title_subjects_[row].native(); }
    lv_subject_t* setting_value_subject(int row) { return setting_value_subjects_[row].native(); }
    lv_subject_t* setting_selected_subject() { return setting_selected_subject_.native(); }
    lv_subject_t* setting_editing_subject() { return setting_editing_subject_.native(); }
    lv_subject_t* setting_hint_subject() { return setting_hint_subject_.native(); }
    lv_subject_t* setting_position_subject() { return setting_position_subject_.native(); }

    bool is_dark_mode() const { return model_.dark_mode(); }
    void set_dark_mode(bool enabled);
    void toggle_dark_mode() { set_dark_mode(!model_.dark_mode()); }

    model::AppPage current_page() const { return model_.current_page(); }
    void show_page(model::AppPage page);
    void request_quit() { quit_requested_subject_.set(true); }

    // The hotspot's settings: the ones in use, and the Settings page's working copy.
    const hotspot::Settings& settings() const { return settings_; }
    void set_settings(const hotspot::Settings& settings);
    // Opens the Settings page on a copy of the settings, with the modem ports found now.
    void open_settings(const std::vector<hotspot::ModemPort>& modems);
    // Where the P25 talkgroup list comes from (P25Hosts.json and P25HostsPrivate.txt), read each time
    // Settings opens.
    void set_p25_host_files(std::string hosts_json, std::string private_hosts) {
        p25_hosts_json_ = std::move(hosts_json);
        p25_private_hosts_ = std::move(private_hosts);
    }
    void settings_pick_move(int direction);
    int settings_selected_row() const { return model_.form().selected(); }
    // Leaves the Settings page. True when settings changed: settings() then holds the new ones.
    bool close_settings();
    bool settings_editing() const { return model_.form().editing(); }
    void settings_select(int direction);
    void settings_adjust(int direction);
    void settings_begin_edit();
    void settings_type(char c);
    void settings_backspace();
    std::string settings_commit_edit();   // an error to show, or ""
    void settings_cancel_edit();

    void log_scroll(int direction);

    // Start/Stop key: asks the app to toggle the hotspot.
    void request_toggle() { toggle_requested_ = true; }
    bool take_toggle_request() {
        const bool requested = toggle_requested_;
        toggle_requested_ = false;
        return requested;
    }

    // Refreshes every page from the engine (on a new status revision, and once a second for the timers).
    void update_status(const hotspot::Status& status, bool running);

private:
    void publish_settings();
    void publish_log(const hotspot::Status& status);
    void publish_info(const hotspot::Status& status);

    model::BaseModel model_;
    hotspot::Settings settings_;
    std::string p25_hosts_json_;
    std::string p25_private_hosts_;
    bool toggle_requested_ = false;
    hotspot::Status last_status_;

    reactive::StringSubject<32> title_subject_;
    reactive::BoolSubject dark_mode_subject_;
    reactive::IntSubject current_page_subject_;
    reactive::BoolSubject quit_requested_subject_;
    reactive::BoolSubject running_subject_;
    reactive::IntSubject link_state_subject_;

    reactive::IntSubject modem_dot_subject_;
    reactive::IntSubject net_dot_subject_;
    reactive::StringSubject<48> slot_chip_subject_;
    reactive::StringSubject<48> call_main_subject_;
    reactive::StringSubject<64> call_sub_subject_;
    reactive::StringSubject<16> call_time_subject_;
    reactive::StringSubject<32> call_country_subject_;
    reactive::StringSubject<16> call_flag_subject_;
    reactive::IntSubject call_tone_subject_;
    std::array<reactive::StringSubject<16>, kHeardRows> heard_src_subjects_;
    std::array<reactive::StringSubject<64>, kHeardRows> heard_info_subjects_;
    std::array<reactive::StringSubject<16>, kHeardRows> heard_when_subjects_;
    std::array<reactive::StringSubject<16>, kHeardRows> heard_flag_subjects_;
    reactive::StringSubject<48> heard_empty_subject_;

    reactive::StringSubject<1024> log_subject_;
    std::array<reactive::StringSubject<16>, kInfoRows> info_title_subjects_;
    std::array<reactive::StringSubject<96>, kInfoRows> info_value_subjects_;

    std::array<reactive::StringSubject<24>, kSettingRows> setting_title_subjects_;
    std::array<reactive::StringSubject<72>, kSettingRows> setting_value_subjects_;
    reactive::IntSubject setting_selected_subject_;
    reactive::BoolSubject setting_editing_subject_;
    reactive::StringSubject<64> setting_hint_subject_;
    reactive::StringSubject<16> setting_position_subject_;
};

} // namespace viewmodel
