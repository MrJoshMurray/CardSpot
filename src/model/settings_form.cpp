/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "settings_form.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace model {
namespace {

constexpr const char* kTitles[SettingsForm::RowCount] = {
    "Callsign", "DMR ID", "ESSID", "DMR freq", "DMR TX freq", "Mode", "Colour code", "Network",
    "Server", "Port", "Password", "Options", "Modem", "DMR RX offset", "DMR TX offset", "TX level",
    "DMR", "P25", "P25 NAC", "P25 talkgroup", "POCSAG", "POCSAG freq", "DAPNET key",
    "P25 RX freq", "P25 TX freq", "P25 RX offset", "P25 TX offset", "Dim screen",
    "Normalise gain", "OLED",
};

constexpr unsigned int kMinHz = 100000000U;    // 100 MHz
constexpr unsigned int kMaxHz = 1000000000U;   // 1 GHz
constexpr unsigned int kFrequencyStepHz = 12500U;
constexpr int kOffsetStepHz = 50;
constexpr int kMaxOffsetHz = 9999;

// "430.0125", as typed on the Settings page.
std::string mhz_text(unsigned int hz) {
    char text[24];
    std::snprintf(text, sizeof(text), "%u.%04u", hz / 1000000U, (hz % 1000000U) / 100U);
    return text;
}

std::string signed_hz(int hz) {
    char text[16];
    std::snprintf(text, sizeof(text), "%+d Hz", hz);
    return text;
}

} // namespace

const std::vector<NetworkPreset>& network_presets() {
    static const std::vector<NetworkPreset> presets = {
        {"BrandMeister", "2341.master.brandmeister.network", 62031},
        {"TGIF", "tgif.network", 62031},
        {"Custom", "", 62031},
    };
    return presets;
}

unsigned int parse_mhz(const std::string& text) {
    if (text.empty()) return 0U;
    unsigned long long whole = 0;
    unsigned long long fraction = 0;
    int fraction_digits = 0;
    bool point = false;
    for (char c : text) {
        if (c == '.') {
            if (point) return 0U;
            point = true;
        } else if (c >= '0' && c <= '9') {
            if (point) {
                if (fraction_digits >= 6) continue;   // finer than 1 Hz
                fraction = fraction * 10 + static_cast<unsigned>(c - '0');
                ++fraction_digits;
            } else {
                whole = whole * 10 + static_cast<unsigned>(c - '0');
                if (whole > 10000) return 0U;
            }
        } else {
            return 0U;
        }
    }
    while (fraction_digits < 6) {
        fraction *= 10;
        ++fraction_digits;
    }
    const unsigned long long hz = whole * 1000000ULL + fraction;
    if (hz < kMinHz || hz > kMaxHz) return 0U;
    return static_cast<unsigned int>(hz);
}

std::string format_mhz(unsigned int hz) {
    char text[24];
    std::snprintf(text, sizeof(text), "%u.%04u MHz", hz / 1000000U, (hz % 1000000U) / 100U);
    return text;
}

void SettingsForm::open(const hotspot::Settings& settings, std::vector<std::pair<std::string, std::string>> modems,
                        std::vector<model::P25Talkgroup> talkgroups) {
    settings_ = settings;
    modems_ = std::move(modems);
    talkgroups_.clear();
    if (!talkgroups.empty()) {
        talkgroups_.push_back({0, "None (link from radio)"});
        for (auto& tg : talkgroups) talkgroups_.push_back(std::move(tg));
        // Keep a talkgroup that is set but not in the list, so it is still shown.
        const auto set = settings_.p25_talkgroup;
        if (set && std::none_of(talkgroups_.begin(), talkgroups_.end(), [&](const auto& t) { return t.number == set; })) {
            auto at = std::find_if(talkgroups_.begin() + 1, talkgroups_.end(), [&](const auto& t) { return t.number > set; });
            talkgroups_.insert(at, {set, "(not in the list)"});
        }
    }
    picking_ = false;
    // Keep a port that is set but not plugged in right now, so it can still be chosen.
    if (settings_.modem_port != "auto") {
        const bool listed = std::any_of(modems_.begin(), modems_.end(),
                                        [&](const auto& m) { return m.first == settings_.modem_port; });
        if (!listed) modems_.insert(modems_.begin(), {settings_.modem_port, settings_.modem_port + " (absent)"});
    }
    editing_ = false;
    changed_ = false;
    buffer_.clear();
    const auto list = rows();
    if (std::find(list.begin(), list.end(), selected_) == list.end()) selected_ = list.front();
}

std::vector<int> SettingsForm::rows() const {
    const auto& s = settings_;
    std::vector<int> list = {Callsign, DmrId, RxFrequency};
    if (s.duplex) list.push_back(TxFrequency);   // simplex: TX follows RX
    list.push_back(RxOffset);
    list.push_back(TxOffset);
    list.push_back(Duplex);
    list.push_back(DmrEnabled);
    if (s.dmr_enabled) {
        for (int row : {Essid, ColorCode, Network, Server, Port, Password, Options, NormaliseGain}) list.push_back(row);
    }
    list.push_back(P25Enabled);
    if (s.p25_enabled) {
        list.push_back(P25Nac);
        list.push_back(P25Talkgroup);
        list.push_back(P25RxFrequency);
        if (hotspot::p25_own_frequency(s)) {
            if (s.duplex) list.push_back(P25TxFrequency);   // simplex: TX follows RX
            list.push_back(P25RxOffset);
            list.push_back(P25TxOffset);
        }
    }
    list.push_back(PocsagEnabled);
    if (s.pocsag_enabled) {
        list.push_back(PocsagFrequency);
        list.push_back(DapnetKey);
    }
    for (int row : {Modem, TxLevel, OledRotate, DimScreen}) list.push_back(row);
    return list;
}

int SettingsForm::selected_index() const {
    const auto list = rows();
    const auto it = std::find(list.begin(), list.end(), selected_);
    return it == list.end() ? 0 : static_cast<int>(it - list.begin());
}

void SettingsForm::select(int direction) {
    if (editing_) return;
    const auto list = rows();
    const int count = static_cast<int>(list.size());
    selected_ = list[static_cast<size_t>((selected_index() + direction + count) % count)];
}

bool SettingsForm::is_text_row(int row) const {
    switch (row) {
        case Callsign:
        case DmrId:
        case RxFrequency:
        case TxFrequency:
        case Server:
        case Port:
        case Password:
        case Options:
        case RxOffset:
        case TxOffset:
        case P25Nac:
        case P25Talkgroup:
        case PocsagFrequency:
        case DapnetKey:
        case P25RxFrequency:
        case P25TxFrequency:
        case P25RxOffset:
        case P25TxOffset:
            return true;
        default:
            return false;
    }
}

bool SettingsForm::adjust(int direction) {
    if (editing_) return false;
    auto& s = settings_;
    switch (selected_) {
        case Essid:
            s.essid = (s.essid + direction + 100) % 100;
            break;
        case RxFrequency: {
            const long long hz = static_cast<long long>(s.rx_frequency_hz) + direction * static_cast<long long>(kFrequencyStepHz);
            if (hz < kMinHz || hz > kMaxHz) return false;
            s.rx_frequency_hz = static_cast<unsigned int>(hz);
            if (!s.duplex) s.tx_frequency_hz = s.rx_frequency_hz;
            break;
        }
        case TxFrequency: {
            const long long hz = static_cast<long long>(s.tx_frequency_hz) + direction * static_cast<long long>(kFrequencyStepHz);
            if (hz < kMinHz || hz > kMaxHz) return false;
            s.tx_frequency_hz = static_cast<unsigned int>(hz);
            break;
        }
        case Duplex:
            s.duplex = !s.duplex;
            if (!s.duplex) s.tx_frequency_hz = s.rx_frequency_hz;
            if (!s.duplex && hotspot::p25_own_frequency(s)) s.p25_tx_frequency_hz = s.p25_rx_frequency_hz;
            break;
        case P25RxFrequency: {
            // Stepping from "same as DMR freq" starts from DMR freq.
            const unsigned int from = hotspot::p25_own_frequency(s) ? s.p25_rx_frequency_hz : s.rx_frequency_hz;
            const long long hz = static_cast<long long>(from) + direction * static_cast<long long>(kFrequencyStepHz);
            if (hz < kMinHz || hz > kMaxHz) return false;
            s.p25_rx_frequency_hz = static_cast<unsigned int>(hz);
            if (!s.duplex || s.p25_tx_frequency_hz == 0U) s.p25_tx_frequency_hz = s.p25_rx_frequency_hz;
            break;
        }
        case P25TxFrequency: {
            const long long hz = static_cast<long long>(s.p25_tx_frequency_hz) + direction * static_cast<long long>(kFrequencyStepHz);
            if (hz < kMinHz || hz > kMaxHz) return false;
            s.p25_tx_frequency_hz = static_cast<unsigned int>(hz);
            break;
        }
        case P25RxOffset:
            s.p25_rx_offset_hz = std::clamp(s.p25_rx_offset_hz + direction * kOffsetStepHz, -kMaxOffsetHz, kMaxOffsetHz);
            break;
        case P25TxOffset:
            s.p25_tx_offset_hz = std::clamp(s.p25_tx_offset_hz + direction * kOffsetStepHz, -kMaxOffsetHz, kMaxOffsetHz);
            break;
        case ColorCode:
            s.color_code = (s.color_code + direction + 16) % 16;
            break;
        case Network: {
            const auto& presets = network_presets();
            const int count = static_cast<int>(presets.size());
            int index = count - 1;
            for (int i = 0; i < count; ++i) {
                if (s.network == presets[i].name) index = i;
            }
            index = (index + direction + count) % count;
            s.network = presets[index].name;
            if (presets[index].server[0] != '\0') {
                s.server = presets[index].server;
                s.port = presets[index].port;
            }
            break;
        }
        case Modem: {
            // "auto" first, then each port found.
            const int count = static_cast<int>(modems_.size()) + 1;
            int index = 0;
            for (int i = 0; i < static_cast<int>(modems_.size()); ++i) {
                if (modems_[i].first == s.modem_port) index = i + 1;
            }
            index = (index + direction + count) % count;
            s.modem_port = index == 0 ? "auto" : modems_[index - 1].first;
            break;
        }
        case RxOffset:
            s.rx_offset_hz = std::clamp(s.rx_offset_hz + direction * kOffsetStepHz, -kMaxOffsetHz, kMaxOffsetHz);
            break;
        case TxOffset:
            s.tx_offset_hz = std::clamp(s.tx_offset_hz + direction * kOffsetStepHz, -kMaxOffsetHz, kMaxOffsetHz);
            break;
        case TxLevel:
            s.tx_level = std::clamp(s.tx_level + direction * 5, 0, 100);
            break;
        case DmrEnabled:
            s.dmr_enabled = !s.dmr_enabled;
            break;
        case NormaliseGain:
            s.normalise_gain = !s.normalise_gain;
            break;
        case OledRotate: {
            static constexpr int kChoices[] = {-1, 0, 180};   // leave the bridge's setting, normal, upside down
            int index = 0;
            for (int i = 0; i < 3; ++i) {
                if (kChoices[i] == s.oled_rotate) index = i;
            }
            s.oled_rotate = kChoices[(index + direction + 3) % 3];
            break;
        }
        case P25Enabled:
            s.p25_enabled = !s.p25_enabled;
            break;
        case PocsagEnabled:
            s.pocsag_enabled = !s.pocsag_enabled;
            break;
        case DimScreen: {
            static constexpr int kChoices[] = {0, 5, 15, 30, 60};
            constexpr int kCount = sizeof(kChoices) / sizeof(kChoices[0]);
            int index = 0;
            for (int i = 0; i < kCount; ++i) {
                if (kChoices[i] == s.dim_screen_s) index = i;
            }
            s.dim_screen_s = kChoices[(index + direction + kCount) % kCount];
            break;
        }
        case PocsagFrequency: {
            const long long hz = static_cast<long long>(s.pocsag_frequency_hz) + direction * static_cast<long long>(kFrequencyStepHz);
            if (hz < kMinHz || hz > kMaxHz) return false;
            s.pocsag_frequency_hz = static_cast<unsigned int>(hz);
            break;
        }
        default:
            return false;
    }
    changed_ = true;
    return true;
}

std::string SettingsForm::raw_value(int row) const {
    const auto& s = settings_;
    switch (row) {
        case Callsign: return s.callsign;
        case DmrId: return s.dmr_id ? std::to_string(s.dmr_id) : std::string();
        case RxFrequency: return mhz_text(s.rx_frequency_hz);
        case TxFrequency: return mhz_text(s.tx_frequency_hz);
        case P25RxFrequency: return hotspot::p25_own_frequency(s) ? mhz_text(s.p25_rx_frequency_hz) : std::string();
        case P25TxFrequency: return mhz_text(s.p25_tx_frequency_hz);
        case P25RxOffset: return std::to_string(s.p25_rx_offset_hz);
        case P25TxOffset: return std::to_string(s.p25_tx_offset_hz);
        case Server: return s.server;
        case Port: return std::to_string(s.port);
        case Password: return s.password;
        case Options: return s.options;
        case RxOffset: return std::to_string(s.rx_offset_hz);
        case TxOffset: return std::to_string(s.tx_offset_hz);
        case P25Nac: {
            char text[8];
            std::snprintf(text, sizeof(text), "%03X", s.p25_nac & 0xFFF);
            return text;
        }
        case P25Talkgroup: return s.p25_talkgroup ? std::to_string(s.p25_talkgroup) : std::string();
        case PocsagFrequency: return mhz_text(s.pocsag_frequency_hz);
        default: return {};
    }
}

bool SettingsForm::begin_edit() {
    if (editing_ || !is_text_row(selected_)) return false;
    editing_ = true;
    if (selected_ == P25Talkgroup && talkgroups_.size() > 1) {
        picking_ = true;
        search_.clear();
        pick_ = 0;
        for (size_t i = 0; i < talkgroups_.size(); ++i) {
            if (talkgroups_[i].number == settings_.p25_talkgroup) pick_ = static_cast<int>(i);
        }
        return true;
    }
    // A password is typed afresh rather than shown.
    buffer_ = (selected_ == Password || selected_ == DapnetKey) ? std::string() : raw_value(selected_);
    return true;
}

void SettingsForm::pick_move(int direction) {
    if (!picking_) return;
    search_.clear();
    pick_ = std::clamp(pick_ + direction, 0, pick_count() - 1);
}

// Jumps to the first talkgroup whose number starts with the digits typed so far.
void SettingsForm::pick_find() {
    for (size_t i = 1; i < talkgroups_.size(); ++i) {
        if (std::to_string(talkgroups_[i].number).rfind(search_, 0) == 0) {
            pick_ = static_cast<int>(i);
            return;
        }
    }
    search_.pop_back();   // nothing starts with that: ignore the digit
}

std::string SettingsForm::pick_title(int index) const {
    if (index < 0 || index >= pick_count()) return {};
    const auto number = talkgroups_[static_cast<size_t>(index)].number;
    return number ? std::to_string(number) : "None";
}

std::string SettingsForm::pick_label(int index) const {
    if (index < 0 || index >= pick_count()) return {};
    std::string label = talkgroups_[static_cast<size_t>(index)].label;
    if (label.size() > 30) label = label.substr(0, 29) + "~";
    return label;
}

void SettingsForm::type(char c) {
    if (picking_) {
        switch (c) {
            case 'f': case 'F': pick_move(-1); break;
            case 'x': case 'X': pick_move(1); break;
            case 'z': case 'Z': pick_move(-6); break;
            case 'c': case 'C': pick_move(6); break;
            default:
                if (std::isdigit(static_cast<unsigned char>(c)) && search_.size() < 5) {
                    search_ += c;
                    pick_find();
                }
                break;
        }
        return;
    }
    if (!editing_ || buffer_.size() >= 64) return;
    switch (selected_) {
        case Callsign:
            if (std::isalnum(static_cast<unsigned char>(c)) && buffer_.size() < 8) {
                buffer_ += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            break;
        case DmrId:
            if (std::isdigit(static_cast<unsigned char>(c)) && buffer_.size() < 7) buffer_ += c;
            break;
        case Port:
        case P25Talkgroup:
            if (std::isdigit(static_cast<unsigned char>(c)) && buffer_.size() < 5) buffer_ += c;
            break;
        case P25Nac:
            if (std::isxdigit(static_cast<unsigned char>(c)) && buffer_.size() < 3) {
                buffer_ += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            break;
        case RxFrequency:
        case TxFrequency:
        case PocsagFrequency:
        case P25RxFrequency:
        case P25TxFrequency:
            if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') buffer_ += c;
            break;
        case RxOffset:
        case TxOffset:
        case P25RxOffset:
        case P25TxOffset:
            if (std::isdigit(static_cast<unsigned char>(c)) || (c == '-' && buffer_.empty())) {
                if (buffer_.size() < 5) buffer_ += c;
            }
            break;
        case Server:
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-') {
                buffer_ += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            break;
        default:   // password, options: anything printable
            if (c >= 32 && c < 127) buffer_ += c;
            break;
    }
}

void SettingsForm::backspace() {
    if (picking_) {
        if (!search_.empty()) search_.pop_back();
        return;
    }
    if (editing_ && !buffer_.empty()) buffer_.pop_back();
}

void SettingsForm::cancel_edit() {
    editing_ = false;
    picking_ = false;
    search_.clear();
    buffer_.clear();
}

std::string SettingsForm::commit_edit() {
    if (!editing_) return {};
    if (picking_) {
        settings_.p25_talkgroup = talkgroups_[static_cast<size_t>(pick_)].number;
        cancel_edit();
        changed_ = true;
        return {};
    }
    auto& s = settings_;
    const std::string text = buffer_;
    switch (selected_) {
        case Callsign:
            if (text.size() < 3) return "Callsign is too short";
            s.callsign = text;
            break;
        case DmrId: {
            const unsigned long id = std::strtoul(text.c_str(), nullptr, 10);
            if (text.size() < 6 || id < 100000UL || id > 9999999UL) return "DMR ID is 7 digits";
            s.dmr_id = static_cast<uint32_t>(id);
            break;
        }
        case RxFrequency:
        case TxFrequency: {
            const unsigned int hz = parse_mhz(text);
            if (hz == 0U) return "Type MHz, e.g. 430.0125";
            if (selected_ == RxFrequency) {
                s.rx_frequency_hz = hz;
                if (!s.duplex) s.tx_frequency_hz = hz;
            } else {
                s.tx_frequency_hz = hz;
            }
            break;
        }
        case Server:
            if (text.empty()) return "Server can't be empty";
            s.server = text;
            s.network = "Custom";
            for (const auto& preset : network_presets()) {
                if (text == preset.server) s.network = preset.name;
            }
            break;
        case Port: {
            const unsigned long port = std::strtoul(text.c_str(), nullptr, 10);
            if (port == 0UL || port > 65535UL) return "Port is 1 to 65535";
            s.port = static_cast<uint16_t>(port);
            break;
        }
        case Password:
            if (text.empty()) {   // nothing typed: keep the old one
                cancel_edit();
                return {};
            }
            s.password = text;
            break;
        case Options:
            s.options = text;
            break;
        case P25Nac:
            if (text.empty()) return "NAC is 3 hex digits, e.g. 293";
            s.p25_nac = static_cast<int>(std::strtol(text.c_str(), nullptr, 16)) & 0xFFF;
            break;
        case PocsagFrequency: {
            const unsigned int hz = parse_mhz(text);
            if (hz == 0U) return "Type MHz, e.g. 439.9875";
            s.pocsag_frequency_hz = hz;
            break;
        }
        case P25RxFrequency: {
            if (text.empty()) {   // blank: back to the same as DMR freq
                s.p25_rx_frequency_hz = 0U;
                s.p25_tx_frequency_hz = 0U;
                break;
            }
            const unsigned int hz = parse_mhz(text);
            if (hz == 0U) return "Type MHz, e.g. 144.9500";
            s.p25_rx_frequency_hz = hz;
            if (!s.duplex || s.p25_tx_frequency_hz == 0U) s.p25_tx_frequency_hz = hz;
            break;
        }
        case P25TxFrequency: {
            const unsigned int hz = parse_mhz(text);
            if (hz == 0U) return "Type MHz, e.g. 144.9500";
            s.p25_tx_frequency_hz = hz;
            break;
        }
        case DapnetKey:
            if (text.empty()) {   // nothing typed: keep the old one
                cancel_edit();
                return {};
            }
            s.dapnet_auth_key = text;
            break;
        case P25Talkgroup: {
            const unsigned long tg = text.empty() ? 0UL : std::strtoul(text.c_str(), nullptr, 10);
            if (tg > 65535UL) return "P25 talkgroups go up to 65535";
            s.p25_talkgroup = static_cast<uint32_t>(tg);
            break;
        }
        case RxOffset:
        case TxOffset: {
            const long hz = std::strtol(text.c_str(), nullptr, 10);
            if (text.empty() || text == "-" || hz < -kMaxOffsetHz || hz > kMaxOffsetHz) return "Offset is -9999 to 9999 Hz";
            (selected_ == RxOffset ? s.rx_offset_hz : s.tx_offset_hz) = static_cast<int>(hz);
            break;
        }
        case P25RxOffset:
        case P25TxOffset: {
            const long hz = std::strtol(text.c_str(), nullptr, 10);
            if (text.empty() || text == "-" || hz < -kMaxOffsetHz || hz > kMaxOffsetHz) return "Offset is -9999 to 9999 Hz";
            (selected_ == P25RxOffset ? s.p25_rx_offset_hz : s.p25_tx_offset_hz) = static_cast<int>(hz);
            break;
        }
        default:
            break;
    }
    editing_ = false;
    buffer_.clear();
    changed_ = true;
    return {};
}

const char* SettingsForm::title(int row) const {
    return (row >= 0 && row < RowCount) ? kTitles[row] : "";
}

std::string SettingsForm::value(int row) const {
    if (editing_ && row == selected_) {
        // Passwords are shown while being typed, so typos can be seen, and starred
        // again once saved.
        return buffer_ + "_";
    }
    const auto& s = settings_;
    switch (row) {
        case Callsign: return s.callsign.empty() ? "not set" : s.callsign;
        case DmrId: return s.dmr_id ? std::to_string(s.dmr_id) : "not set";
        case Essid: {
            if (s.essid == 0) return "None";
            char text[8];
            std::snprintf(text, sizeof(text), "%02d", s.essid);
            return text;
        }
        case RxFrequency: return format_mhz(s.rx_frequency_hz);
        case TxFrequency: return s.duplex ? format_mhz(s.tx_frequency_hz) : "Same as DMR freq";
        case Duplex: return s.duplex ? "Duplex" : "Simplex";
        case ColorCode: return std::to_string(s.color_code);
        case Network: return s.network;
        case Server: return s.server.empty() ? "not set" : s.server;
        case Port: return std::to_string(s.port);
        case Password: return s.password.empty() ? "not set" : "******";
        case Options: return s.options.empty() ? "none" : s.options;
        case Modem: {
            if (s.modem_port == "auto") return "Auto";
            for (const auto& modem : modems_) {
                if (modem.first == s.modem_port) return modem.second;
            }
            return s.modem_port;
        }
        case RxOffset: return signed_hz(s.rx_offset_hz);
        case TxOffset: return signed_hz(s.tx_offset_hz);
        case TxLevel: return std::to_string(s.tx_level) + "%";
        case DmrEnabled: return s.dmr_enabled ? "On" : "Off";
        case NormaliseGain: return s.normalise_gain ? "On" : "Off";
        case OledRotate:
            if (s.oled_rotate < 0) return "As set on bridge";
            return s.oled_rotate == 180 ? "Upside down" : "Normal";
        case P25Enabled: return s.p25_enabled ? "On" : "Off";
        case P25Nac: {
            char text[8];
            std::snprintf(text, sizeof(text), "%03X", s.p25_nac & 0xFFF);
            return text;
        }
        case P25Talkgroup: {
            if (!s.p25_talkgroup) return "None (link from radio)";
            std::string text = std::to_string(s.p25_talkgroup);
            for (const auto& tg : talkgroups_) {
                if (tg.number == s.p25_talkgroup && tg.label != "(not in the list)") {
                    text += " " + tg.label;
                    break;
                }
            }
            if (text.size() > 26) text = text.substr(0, 25) + "~";
            return text;
        }
        case PocsagEnabled: return s.pocsag_enabled ? "On" : "Off";
        case DimScreen:
            if (s.dim_screen_s <= 0) return "Off";
            return s.dim_screen_s % 60 == 0 ? std::to_string(s.dim_screen_s / 60) + " min"
                                            : std::to_string(s.dim_screen_s) + " sec";
        case PocsagFrequency: return format_mhz(s.pocsag_frequency_hz);
        case DapnetKey: return s.dapnet_auth_key.empty() ? "not set" : "******";
        case P25RxFrequency: return hotspot::p25_own_frequency(s) ? format_mhz(s.p25_rx_frequency_hz) : "Same as DMR freq";
        case P25TxFrequency: return format_mhz(s.p25_tx_frequency_hz);
        case P25RxOffset: return signed_hz(s.p25_rx_offset_hz);
        case P25TxOffset: return signed_hz(s.p25_tx_offset_hz);
        default: return {};
    }
}

const char* SettingsForm::hint() const {
    if (picking_) return "F/X move  Z/C page  0-9 find  ENTER pick";
    if (selected_ == P25Talkgroup && talkgroups_.size() > 1) return "F/X row   ENTER choose   ESC done";
    if (editing_) return selected_ == P25RxFrequency ? "Type, blank = same as DMR   ENTER save" : "Type   ENTER save   ESC cancel";
    if (is_text_row(selected_)) {
        const bool steps = selected_ == RxFrequency || selected_ == TxFrequency || selected_ == RxOffset
                        || selected_ == TxOffset || selected_ == PocsagFrequency || selected_ == P25RxFrequency
                        || selected_ == P25TxFrequency || selected_ == P25RxOffset || selected_ == P25TxOffset;
        return steps ? "F/X row   Z/C step   ENTER type   ESC done" : "F/X row   ENTER edit   ESC done";
    }
    return "F/X row   Z/C change   ESC done";
}

} // namespace model
