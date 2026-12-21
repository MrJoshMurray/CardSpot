/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "base_viewmodel.h"
#include "callsign_country.h"

#include <algorithm>
#include <cctype>
#include <utility>
#include <chrono>
#include <cstdio>
#include <string>

#if !defined(_WIN32)
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#endif

namespace viewmodel {
namespace {

constexpr int32_t kGrey = 0;
constexpr int32_t kAmber = 1;
constexpr int32_t kGreen = 2;
constexpr int32_t kRed = 3;

std::string clock_text(int seconds) {
    char text[16];
    std::snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
    return text;
}

std::string ago_text(std::chrono::system_clock::time_point when) {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now() - when).count();
    char text[16];
    if (seconds < 60) std::snprintf(text, sizeof(text), "%llds", static_cast<long long>(std::max<long long>(seconds, 0)));
    else if (seconds < 3600) std::snprintf(text, sizeof(text), "%lldm", static_cast<long long>(seconds / 60));
    else std::snprintf(text, sizeof(text), "%lldh", static_cast<long long>(seconds / 3600));
    return text;
}

std::string destination(const hotspot::Call& call) {
    return (call.group ? "TG " : "PC ") + std::to_string(call.dst_id);
}

// "/dev/serial/by-id/usb-ESP32-S3-BRIDGE_ESP32-S3-BRIDGE_<serial>-if00" -> "ESP32-S3-BRIDGE"; "/dev/ttyACM0" -> "ttyACM0".
std::string port_label(const std::string& path) {
    std::string name = path.substr(path.rfind('/') + 1);
    if (name.rfind("usb-", 0) == 0) name = name.substr(4);
    const auto cut = name.find('_');
    if (path.find("/by-id/") != std::string::npos && cut != std::string::npos) name = name.substr(0, cut);
    return name;
}

// "No modem found: plug in the bridge" -> ("No modem found", "Plug in the bridge").
std::pair<std::string, std::string> split_problem(const std::string& problem) {
    const auto at = problem.find(": ");
    if (at == std::string::npos) return {problem, {}};
    std::string detail = problem.substr(at + 2);
    if (!detail.empty()) detail[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(detail[0])));
    return {problem.substr(0, at), detail};
}

std::string first_ipv4() {
#if defined(_WIN32)
    return {};
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return {};
    std::string address;
    for (auto* entry = list; entry != nullptr; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET) continue;
        if ((entry->ifa_flags & IFF_LOOPBACK) || !(entry->ifa_flags & IFF_UP)) continue;
        char text[INET_ADDRSTRLEN] = {};
        const auto* in = reinterpret_cast<const sockaddr_in*>(entry->ifa_addr);
        if (inet_ntop(AF_INET, &in->sin_addr, text, sizeof(text))) {
            address = std::string(text) + " (" + entry->ifa_name + ")";
            break;
        }
    }
    freeifaddrs(list);
    return address;
#endif
}

} // namespace

BaseViewModel::BaseViewModel()
    : title_subject_("CardSpot"),
      dark_mode_subject_(true),
      current_page_subject_(static_cast<int32_t>(model::AppPage::Status)) {
    current_page_subject_.set_min(0);
    current_page_subject_.set_max(static_cast<int32_t>(model::AppPage::Settings));
    for (int row = 0; row < kInfoRows; ++row) {
        static constexpr const char* kTitles[kInfoRows] = {"Modem", "Firmware", "Login ID", "DMR", "P25", "DAPNET", "IP"};
        info_title_subjects_[row].set(kTitles[row]);
    }
    update_status(last_status_, false);
}

BaseViewModel::~BaseViewModel() = default;

void BaseViewModel::set_dark_mode(bool enabled) {
    model_.set_dark_mode(enabled);
    dark_mode_subject_.set(enabled);
}

void BaseViewModel::show_page(model::AppPage page) {
    model_.set_current_page(page);
    if (page == model::AppPage::Log) model_.set_log_scroll(0);
    current_page_subject_.set(static_cast<int32_t>(page));
    if (page == model::AppPage::Log) publish_log(last_status_);
}

void BaseViewModel::set_settings(const hotspot::Settings& settings) {
    settings_ = settings;
    update_status(last_status_, running_subject_.value());
}

void BaseViewModel::open_settings(const std::vector<hotspot::ModemPort>& modems) {
    std::vector<std::pair<std::string, std::string>> choices;
    for (const auto& modem : modems) choices.emplace_back(modem.path, modem.label);
    model_.form().open(settings_, std::move(choices),
                       model::load_p25_talkgroups(p25_hosts_json_, p25_private_hosts_));
    publish_settings();
    show_page(model::AppPage::Settings);
}

bool BaseViewModel::close_settings() {
    auto& form = model_.form();
    form.cancel_edit();
    const bool changed = form.changed();
    if (changed) settings_ = form.settings();
    show_page(model::AppPage::Status);
    update_status(last_status_, running_subject_.value());
    return changed;
}

void BaseViewModel::settings_select(int direction) {
    model_.form().select(direction);
    publish_settings();
}

void BaseViewModel::settings_adjust(int direction) {
    model_.form().adjust(direction);
    publish_settings();
}

void BaseViewModel::settings_begin_edit() {
    model_.form().begin_edit();
    publish_settings();
}

void BaseViewModel::settings_type(char c) {
    model_.form().type(c);
    publish_settings();
}

void BaseViewModel::settings_pick_move(int direction) {
    model_.form().pick_move(direction);
    publish_settings();
}

void BaseViewModel::settings_backspace() {
    model_.form().backspace();
    publish_settings();
}

std::string BaseViewModel::settings_commit_edit() {
    const std::string error = model_.form().commit_edit();
    publish_settings();
    return error;
}

void BaseViewModel::settings_cancel_edit() {
    model_.form().cancel_edit();
    publish_settings();
}

void BaseViewModel::publish_settings() {
    const auto& form = model_.form();
    if (form.picking()) {
        // The rows show the talkgroup list instead, the chosen one kept two rows from the top where possible.
        const int count = form.pick_count();
        const int selected = form.pick_index();
        const int first = std::clamp(selected - 2, 0, std::max(0, count - kSettingRows));
        for (int row = 0; row < kSettingRows; ++row) {
            const int index = first + row;
            setting_title_subjects_[row].set(form.pick_title(index).c_str());
            setting_value_subjects_[row].set(form.pick_label(index).c_str());
        }
        setting_selected_subject_.set(selected - first);
        setting_editing_subject_.set(true);
        setting_hint_subject_.set(form.hint());
        char position[16];
        std::snprintf(position, sizeof(position), "%d/%d", selected + 1, count);
        setting_position_subject_.set(position);
        return;
    }
    const auto rows = form.rows();
    const int count = static_cast<int>(rows.size());
    const int selected = form.selected_index();
    // Keep the selected row in view, two rows from the top where possible.
    const int first = std::clamp(selected - 2, 0, std::max(0, count - kSettingRows));
    for (int row = 0; row < kSettingRows; ++row) {
        const int index = first + row;
        setting_title_subjects_[row].set(index < count ? form.title(rows[static_cast<size_t>(index)]) : "");
        setting_value_subjects_[row].set(index < count ? form.value(rows[static_cast<size_t>(index)]).c_str() : "");
    }
    setting_selected_subject_.set(selected - first);
    setting_editing_subject_.set(form.editing());
    setting_hint_subject_.set(form.hint());
    char position[16];
    std::snprintf(position, sizeof(position), "%d/%d", selected + 1, count);
    setting_position_subject_.set(position);
}

void BaseViewModel::log_scroll(int direction) {
    const int lines = static_cast<int>(last_status_.log.size());
    const int max_scroll = std::max(0, lines - kLogLines);
    model_.set_log_scroll(std::clamp(model_.log_scroll() + direction * 3, 0, max_scroll));
    publish_log(last_status_);
}

void BaseViewModel::publish_log(const hotspot::Status& status) {
    const int lines = static_cast<int>(status.log.size());
    const int end = std::max(0, lines - model_.log_scroll());
    const int begin = std::max(0, end - kLogLines);
    std::string text;
    for (int i = begin; i < end; ++i) {
        std::string line = status.log[static_cast<size_t>(i)];
        if (line.size() > 60) line = line.substr(0, 59) + "~";
        if (!text.empty()) text += '\n';
        text += line;
    }
    if (text.empty()) text = "Nothing logged yet.";
    if (text.size() > 1000) text = text.substr(text.size() - 1000);
    log_subject_.set(text.c_str());
}

void BaseViewModel::publish_info(const hotspot::Status& status) {
    const auto& s = settings_;
    const std::string modem = !status.modem_port.empty() ? port_label(status.modem_port)
                            : s.modem_port == "auto"     ? "Auto: none found"
                                                         : port_label(s.modem_port) + " (absent)";
    info_value_subjects_[0].set(modem.c_str());
    info_value_subjects_[1].set(status.modem_description.empty() ? "-" : status.modem_description.c_str());

    std::string id = s.dmr_id ? std::to_string(hotspot::login_id(s)) : std::string("not set");
    if (!s.callsign.empty()) id = s.callsign + "  " + id;
    info_value_subjects_[2].set(id.c_str());
    const char* net = "Off";
    switch (status.net) {
        case hotspot::NetState::Connecting: net = "Connecting"; break;
        case hotspot::NetState::Connected: net = "Logged in"; break;
        case hotspot::NetState::LoginFailed: net = "Login refused"; break;
        case hotspot::NetState::Error: net = "Error"; break;
        default: break;
    }
    // The usual Homebrew port goes unsaid, so a long server name still fits.
    const std::string server = s.port == 62031 ? s.server : s.server + ":" + std::to_string(s.port);
    const std::string dmr = s.dmr_enabled ? std::string(net) + "  " + server : std::string("Off");
    info_value_subjects_[3].set(dmr.c_str());
    std::string p25 = "Off";
    if (s.p25_enabled) {
        p25 = !status.p25_running ? std::string("Gateway not running")
                                  : (status.p25_link.empty() ? std::string("Not linked") : status.p25_link);
        if (status.p25_reflectors >= 0) p25 += "  (" + std::to_string(status.p25_reflectors) + " reflectors)";
        char nac[16];
        std::snprintf(nac, sizeof(nac), "  NAC %03X", s.p25_nac & 0xFFF);
        p25 += nac;
    }
    info_value_subjects_[4].set(p25.c_str());
    std::string dapnet = "Off";
    if (s.pocsag_enabled) {
        dapnet = !status.dapnet_running ? std::string("Gateway not running")
                                        : (status.dapnet_link.empty() ? std::string("Connecting") : status.dapnet_link);
        dapnet += "  " + model::format_mhz(s.pocsag_frequency_hz) + "  " + std::to_string(status.pages_sent) + " sent";
    }
    info_value_subjects_[5].set(dapnet.c_str());
    const std::string ip = first_ipv4();
    info_value_subjects_[6].set(ip.empty() ? "No network" : ip.c_str());
}

void BaseViewModel::update_status(const hotspot::Status& status, bool running) {
    last_status_ = status;
    running_subject_.set(running);
    const auto& s = settings_;

    // Chips along the top of the Status page.
    switch (status.modem) {
        case hotspot::ModemState::Ready: modem_dot_subject_.set(kGreen); break;
        case hotspot::ModemState::Opening: modem_dot_subject_.set(kAmber); break;
        case hotspot::ModemState::NotFound:
        case hotspot::ModemState::Error: modem_dot_subject_.set(kRed); break;
        default: modem_dot_subject_.set(kGrey); break;
    }
    if (!s.dmr_enabled) {
        // P25 only: the light shows the P25 gateway.
        const bool up = (!s.p25_enabled || status.p25_running) && (!s.pocsag_enabled || status.dapnet_link == "Logged in");
        net_dot_subject_.set(!running ? kGrey : up ? kGreen : kAmber);
    } else switch (status.net) {
        case hotspot::NetState::Connected: net_dot_subject_.set(kGreen); break;
        case hotspot::NetState::Connecting: net_dot_subject_.set(kAmber); break;
        case hotspot::NetState::LoginFailed:
        case hotspot::NetState::Error: net_dot_subject_.set(kRed); break;
        default: net_dot_subject_.set(kGrey); break;
    }
    char slot_text[48];
    // S or D for simplex or duplex, so all three modes fit.
    std::snprintf(slot_text, sizeof(slot_text), "%s%s%s%s", s.dmr_enabled ? "DMR " : "", s.p25_enabled ? "P25 " : "",
                  s.pocsag_enabled ? "POCSAG " : "", s.duplex ? "D" : "S");
    slot_chip_subject_.set(slot_text);

    // The call panel: a call in progress, or what the hotspot is doing.
    int active_slot = -1;   // 0 = P25, 1 and 2 = DMR slots
    for (int slot = 2; slot >= 0; --slot) {
        if (status.active[slot] && hotspot::call_shown(status.calls[slot])) active_slot = slot;   // not kerchunks
    }
    int link = 0;
    const bool dmr_ready = !s.dmr_enabled || status.net == hotspot::NetState::Connected;
    const bool p25_ready = !s.p25_enabled || status.p25_running;
    const bool dapnet_ready = !s.pocsag_enabled || status.dapnet_link == "Logged in";
    if (status.modem == hotspot::ModemState::Ready && dmr_ready && p25_ready && dapnet_ready) link = 1;

    if (active_slot >= 0) {
        const auto& call = status.calls[active_slot];
        call_main_subject_.set(call.src.c_str());
        const auto country = model::callsign_country(call.src);
        call_country_subject_.set(country.name ? country.name : "");
        call_flag_subject_.set(country.flag ? country.flag : "");
        // The caller's first name from the ID file leads the line, just under their callsign.
        const std::string sub = (call.name.empty() ? std::string() : call.name + "   ") + destination(call) + "   " + (call.p25 ? std::string("P25") : "TS" + std::to_string(call.slot))
                              + "   " + (call.network ? "Network" : "Your radio");
        call_sub_subject_.set(sub.c_str());
        const int seconds = static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(
                                                 std::chrono::steady_clock::now() - call.started).count());
        call_time_subject_.set(clock_text(std::max(seconds, 0)).c_str());
        call_tone_subject_.set(static_cast<int32_t>(call.network ? CallTone::Network : CallTone::Rf));
        link = call.network ? 2 : 3;
    } else {
        call_time_subject_.set("");
        call_country_subject_.set("");
        call_flag_subject_.set("");
        std::string where = model::format_mhz(hotspot::active_radio(s).rx_hz);
        if (s.dmr_enabled) where += "   " + s.network;
        if (s.p25_enabled) where += "   P25 " + (status.p25_link.empty() || status.p25_link == "Not linked" ? std::string("unlinked") : status.p25_link);
        if (!running && status.engine != hotspot::EngineState::NeedsSetup) {
            call_main_subject_.set("Stopped");
            call_sub_subject_.set("Press 7 to start the hotspot");
            call_tone_subject_.set(static_cast<int32_t>(CallTone::Idle));
        } else if (status.engine == hotspot::EngineState::NeedsSetup) {
            call_main_subject_.set(status.problem.c_str());
            call_sub_subject_.set("Press 8 for Settings");
            call_tone_subject_.set(static_cast<int32_t>(CallTone::Problem));
        } else if (!status.problem.empty() && link == 0) {
            const auto [main, detail] = split_problem(status.problem);
            call_main_subject_.set(main.c_str());
            call_sub_subject_.set(detail.empty() ? where.c_str() : detail.c_str());
            call_tone_subject_.set(static_cast<int32_t>(CallTone::Problem));
        } else if (link == 1) {
            call_main_subject_.set("Listening");
            call_sub_subject_.set(where.c_str());
            call_tone_subject_.set(static_cast<int32_t>(CallTone::Idle));
        } else {
            call_main_subject_.set(status.modem == hotspot::ModemState::Ready ? "Connecting..." : "Starting...");
            call_sub_subject_.set(where.c_str());
            call_tone_subject_.set(static_cast<int32_t>(CallTone::Idle));
        }
    }
    link_state_subject_.set(link);

    // Last heard.
    for (int row = 0; row < kHeardRows; ++row) {
        if (row < static_cast<int>(status.heard.size())) {
            const auto& call = status.heard[static_cast<size_t>(row)];
            if (call.page) {
                // A page sent from DAPNET: its RIC, and the message (or the RIC again for a tone-only page).
                heard_src_subjects_[row].set("Page");
                const std::string info = call.text.empty() ? "RIC " + std::to_string(call.dst_id) : call.text;
                heard_info_subjects_[row].set(info.c_str());
                heard_when_subjects_[row].set(ago_text(call.ended).c_str());
                heard_flag_subjects_[row].set("");
                continue;
            }
            heard_src_subjects_[row].set(call.src.c_str());
            const auto country = model::callsign_country(call.src);
            heard_flag_subjects_[row].set(country.flag ? country.flag : "");
            // The caller's first name, cut short so the rest of the row still fits.
            std::string name = call.name.substr(0, 10);
            if (!name.empty()) name += "  ";
            char info[64];
            std::snprintf(info, sizeof(info), "%s%s  %.0fs%s%s", name.c_str(), destination(call).c_str(), call.duration_s,
                          call.p25 ? "  P25" : "", call.network ? "" : "  RF");
            heard_info_subjects_[row].set(info);
            heard_when_subjects_[row].set(ago_text(call.ended).c_str());
        } else {
            heard_src_subjects_[row].set("");
            heard_info_subjects_[row].set("");
            heard_when_subjects_[row].set("");
            heard_flag_subjects_[row].set("");
        }
    }
    heard_empty_subject_.set(status.heard.empty() ? "No calls heard yet" : "");

    if (model_.current_page() == model::AppPage::Log) publish_log(status);
    publish_info(status);
}

} // namespace viewmodel
