/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "hotspot_settings.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace hotspot {
namespace {

std::string trim(const std::string& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return text.substr(begin, end - begin);
}

long long to_number(const std::string& text, long long fallback) {
    if (text.empty()) return fallback;
    char* end = nullptr;
    const long long value = std::strtoll(text.c_str(), &end, 10);
    return (end && *end == '\0') ? value : fallback;
}

bool ensure_parent(const std::string& path, std::string& error) {
    const std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (parent.empty()) return true;
    std::error_code ec;
    std::filesystem::create_directories(parent, ec);
    if (ec) {
        error = "cannot create " + parent.string() + ": " + ec.message();
        return false;
    }
    return true;
}

// Writes to a temporary file and renames it over the old one, so a crash never leaves half a file.
bool write_file(const std::string& path, const std::string& text, std::string& error) {
    if (!ensure_parent(path, error)) return false;
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        if (!out) {
            error = "cannot write " + temp;
            return false;
        }
        out << text;
        if (!out) {
            error = "write failed for " + temp;
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        error = "cannot replace " + path + ": " + ec.message();
        return false;
    }
    return true;
}

std::string hex3(int value) {
    char text[8];
    std::snprintf(text, sizeof(text), "%03X", value & 0xFFF);
    return text;
}

} // namespace

bool load_settings(const std::string& path, Settings& s, std::string& error) {
    std::ifstream in(path);
    if (!in) {
        error = "no settings file yet";
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));
        if (key == "callsign") s.callsign = value;
        else if (key == "dmr_id") s.dmr_id = static_cast<uint32_t>(to_number(value, s.dmr_id));
        else if (key == "essid") s.essid = static_cast<int>(to_number(value, s.essid));
        else if (key == "rx_frequency_hz") s.rx_frequency_hz = static_cast<uint32_t>(to_number(value, s.rx_frequency_hz));
        else if (key == "tx_frequency_hz") s.tx_frequency_hz = static_cast<uint32_t>(to_number(value, s.tx_frequency_hz));
        else if (key == "duplex") s.duplex = value == "1";
        else if (key == "color_code") s.color_code = static_cast<int>(to_number(value, s.color_code));
        else if (key == "network") s.network = value;
        else if (key == "server") s.server = value;
        else if (key == "port") s.port = static_cast<uint16_t>(to_number(value, s.port));
        else if (key == "password") s.password = value;
        else if (key == "options") s.options = value;
        else if (key == "modem_port") s.modem_port = value.empty() ? "auto" : value;
        else if (key == "rx_offset_hz") s.rx_offset_hz = static_cast<int>(to_number(value, s.rx_offset_hz));
        else if (key == "tx_offset_hz") s.tx_offset_hz = static_cast<int>(to_number(value, s.tx_offset_hz));
        else if (key == "tx_level") s.tx_level = static_cast<int>(to_number(value, s.tx_level));
        else if (key == "dmr_enabled") s.dmr_enabled = value != "0";
        else if (key == "p25_enabled") s.p25_enabled = value == "1";
        else if (key == "p25_nac") s.p25_nac = static_cast<int>(std::strtol(value.c_str(), nullptr, 16)) & 0xFFF;
        else if (key == "p25_talkgroup") s.p25_talkgroup = static_cast<uint32_t>(to_number(value, s.p25_talkgroup));
        else if (key == "p25_rx_frequency_hz") s.p25_rx_frequency_hz = static_cast<uint32_t>(to_number(value, s.p25_rx_frequency_hz));
        else if (key == "p25_tx_frequency_hz") s.p25_tx_frequency_hz = static_cast<uint32_t>(to_number(value, s.p25_tx_frequency_hz));
        else if (key == "p25_rx_offset_hz") s.p25_rx_offset_hz = static_cast<int>(to_number(value, s.p25_rx_offset_hz));
        else if (key == "p25_tx_offset_hz") s.p25_tx_offset_hz = static_cast<int>(to_number(value, s.p25_tx_offset_hz));
        else if (key == "pocsag_enabled") s.pocsag_enabled = value == "1";
        else if (key == "pocsag_frequency_hz") s.pocsag_frequency_hz = static_cast<uint32_t>(to_number(value, s.pocsag_frequency_hz));
        else if (key == "dapnet_auth_key") s.dapnet_auth_key = value;
        else if (key == "dapnet_server") s.dapnet_server = value.empty() ? s.dapnet_server : value;
        else if (key == "dapnet_port") s.dapnet_port = static_cast<uint16_t>(to_number(value, s.dapnet_port));
        else if (key == "dim_screen_s") s.dim_screen_s = static_cast<int>(to_number(value, s.dim_screen_s));
        else if (key == "normalise_gain") s.normalise_gain = value == "1";
        else if (key == "oled_rotate") s.oled_rotate = value == "180" || value == "1" ? 180 : value == "0" ? 0 : -1;
    }
    return true;
}

namespace {
std::string settings_text(const Settings& s) {
    std::ostringstream out;
    out << "# CardSpot settings (written by the app)\n"
        << "callsign=" << s.callsign << '\n'
        << "dmr_id=" << s.dmr_id << '\n'
        << "essid=" << s.essid << '\n'
        << "rx_frequency_hz=" << s.rx_frequency_hz << '\n'
        << "tx_frequency_hz=" << s.tx_frequency_hz << '\n'
        << "duplex=" << (s.duplex ? 1 : 0) << '\n'
        << "color_code=" << s.color_code << '\n'
        << "network=" << s.network << '\n'
        << "server=" << s.server << '\n'
        << "port=" << s.port << '\n'
        << "password=" << s.password << '\n'
        << "options=" << s.options << '\n'
        << "modem_port=" << s.modem_port << '\n'
        << "rx_offset_hz=" << s.rx_offset_hz << '\n'
        << "tx_offset_hz=" << s.tx_offset_hz << '\n'
        << "tx_level=" << s.tx_level << '\n'
        << "dmr_enabled=" << (s.dmr_enabled ? 1 : 0) << '\n'
        << "p25_enabled=" << (s.p25_enabled ? 1 : 0) << '\n'
        << "p25_nac=" << hex3(s.p25_nac) << '\n'
        << "p25_talkgroup=" << s.p25_talkgroup << '\n'
        << "p25_rx_frequency_hz=" << s.p25_rx_frequency_hz << '\n'
        << "p25_tx_frequency_hz=" << s.p25_tx_frequency_hz << '\n'
        << "p25_rx_offset_hz=" << s.p25_rx_offset_hz << '\n'
        << "p25_tx_offset_hz=" << s.p25_tx_offset_hz << '\n'
        << "pocsag_enabled=" << (s.pocsag_enabled ? 1 : 0) << '\n'
        << "pocsag_frequency_hz=" << s.pocsag_frequency_hz << '\n'
        << "dapnet_auth_key=" << s.dapnet_auth_key << '\n'
        << "dapnet_server=" << s.dapnet_server << '\n'
        << "dapnet_port=" << s.dapnet_port << '\n'
        << "dim_screen_s=" << s.dim_screen_s << '\n'
        << "normalise_gain=" << (s.normalise_gain ? 1 : 0) << '\n'
        << "oled_rotate=" << s.oled_rotate << '\n';
    return out.str();
}
} // namespace

bool save_settings(const std::string& path, const Settings& s, std::string& error) {
    return write_file(path, settings_text(s), error);
}

bool same_radio_settings(const Settings& a, const Settings& b) {
    Settings copy = b;
    copy.dim_screen_s = a.dim_screen_s;
    copy.normalise_gain = a.normalise_gain;   // the host reads it live
    return settings_text(a) == settings_text(copy);
}

std::string validate(const Settings& s) {
    if (!s.dmr_enabled && !s.p25_enabled && !s.pocsag_enabled) return "Turn on DMR, P25 or POCSAG";
    if (s.callsign.size() < 3) return "Set your callsign";
    if (s.dmr_id < 100000 || s.dmr_id > 9999999) return "Set your DMR ID";
    if (s.dmr_enabled && s.server.empty()) return "Set the network server";
    if (s.dmr_enabled && s.password.empty()) return "Set the network password";
    if (s.p25_talkgroup > 65535) return "P25 talkgroups go up to 65535";
    if (s.pocsag_enabled && s.dapnet_auth_key.empty()) return "Set the DAPNET auth key";
    if (s.pocsag_enabled && s.pocsag_frequency_hz < 100000000) return "Set the POCSAG frequency";
    if (s.rx_frequency_hz < 100000000 || s.tx_frequency_hz < 100000000) return "Set the frequencies";
    if (s.duplex && s.rx_frequency_hz == s.tx_frequency_hz) return "Duplex needs split RX/TX";
    if (s.p25_enabled && p25_own_frequency(s)) {
        const uint32_t p25_tx = s.duplex ? s.p25_tx_frequency_hz : s.p25_rx_frequency_hz;   // simplex: TX = RX
        if (s.p25_rx_frequency_hz < 100000000 || p25_tx < 100000000) return "Set the P25 frequencies";
        if (s.duplex && s.p25_rx_frequency_hz == p25_tx) return "Duplex needs split P25 RX/TX";
        // One hat, one frequency: DMR and P25 can only run together when they share it.
        if (s.dmr_enabled && (s.p25_rx_frequency_hz != s.rx_frequency_hz || p25_tx != s.tx_frequency_hz)) {
            return "DMR and P25 freqs differ: M swaps";
        }
    }
    return {};
}

bool p25_own_frequency(const Settings& s) {
    return s.p25_rx_frequency_hz != 0;
}

Radio active_radio(const Settings& s) {
    if (s.p25_enabled && !s.dmr_enabled && p25_own_frequency(s)) {
        return {s.p25_rx_frequency_hz, s.duplex ? s.p25_tx_frequency_hz : s.p25_rx_frequency_hz, s.p25_rx_offset_hz,
                s.p25_tx_offset_hz};
    }
    return {s.rx_frequency_hz, s.tx_frequency_hz, s.rx_offset_hz, s.tx_offset_hz};
}

std::string swap_voice_mode(Settings& s) {
    if (s.dmr_enabled && !s.p25_enabled) {
        s.dmr_enabled = false;
        s.p25_enabled = true;
        return "P25";
    }
    s.dmr_enabled = true;
    s.p25_enabled = false;
    return "DMR";
}

uint32_t login_id(const Settings& s) {
    if (s.essid > 0 && s.essid < 100) return s.dmr_id * 100U + static_cast<uint32_t>(s.essid);
    return s.dmr_id;
}

bool write_ini(const std::string& path, const Settings& s, const std::string& modem_port,
               const std::string& id_file, std::string& error) {
    const Radio radio = active_radio(s);
    std::ostringstream ini;
    ini << "# Written by CardSpot each time the hotspot starts. Edit the settings in the app instead.\n"
        << "[General]\n"
        << "Callsign=" << s.callsign << '\n'
        << "Id=" << s.dmr_id << '\n'
        << "Timeout=180\n"
        << "Duplex=" << (s.duplex ? 1 : 0) << '\n'
        << "RFModeHang=10\n"
        << "NetModeHang=3\n"
        << "Daemon=0\n\n"
        << "[Log]\n"
        << "MQTTLevel=1\n"
        // CARDSPOT_DEBUG=1 also prints MMDVMHost's log on stdout, for running the app from a terminal.
        << "DisplayLevel=" << (std::getenv("CARDSPOT_DEBUG") ? 1 : 0) << "\n\n"
        << "[MQTT]\n"
        << "Host=127.0.0.1\nPort=1883\nAuth=0\nUsername=\nPassword=\nKeepalive=60\nName=cardspot\n\n"
        << "[CW Id]\nEnable=0\nTime=10\n\n"
        << "[DMR Id Lookup]\n"
        << "File=" << id_file << '\n'
        << "Time=24\n\n"
        << "[Modem]\n"
        << "Protocol=uart\n"
        << "UARTPort=" << modem_port << '\n'
        << "UARTSpeed=115200\n"
        << "RXFrequency=" << radio.rx_hz << '\n'
        << "TXFrequency=" << radio.tx_hz << '\n'
        << "TXInvert=1\nRXInvert=0\nPTTInvert=0\nTXDelay=100\n"
        << "RXOffset=" << radio.rx_offset_hz << '\n'
        << "TXOffset=" << radio.tx_offset_hz << '\n'
        << "DMRDelay=0\nRXLevel=50\n"
        << "TXLevel=" << s.tx_level << '\n'
        << "RXDCOffset=0\nTXDCOffset=0\nRFLevel=100\n"
        << "RSSIMappingFile=\nUseCOSAsLockout=0\nTrace=0\nDebug=0\n\n"
        << "[Transparent Data]\nEnable=0\n\n"
        << "[DMR]\n"
        << "Enable=" << (s.dmr_enabled ? 1 : 0) << '\n'
        << "Id=" << login_id(s) << '\n'
        << "Beacons=0\nBeaconInterval=60\nBeaconDuration=3\n"
        << "ColorCode=" << s.color_code << '\n'
        << "SelfOnly=0\nEmbeddedLCOnly=1\nDumpTAData=0\nCallHang=3\nTXHang=4\nProtect=0\n\n"
        << "[DMR Trunking]\nEnable=0\n\n"
        << "[DMR Network]\n"
        << "Enable=" << (s.dmr_enabled ? 1 : 0) << '\n'
        << "LocalAddress=0.0.0.0\n"
        << "LocalPort=62032\n"
        << "GatewayAddress=" << s.server << '\n'
        << "GatewayPort=" << s.port << '\n'
        << "Jitter=360\n"
        // A simplex hotspot only uses slot 2; a duplex one uses both.
        << "Slot1=" << (s.duplex ? 1 : 0) << '\n'
        << "Slot2=1\n"
        << "Debug=0\n\n"
        // P25 (NAC in hex); the ID is the DMR ID. It talks to the P25Gateway the app runs.
        << "[P25]\n"
        << "Enable=" << (s.p25_enabled ? 1 : 0) << '\n'
        << "Id=" << s.dmr_id << '\n'
        << "NAC=" << hex3(s.p25_nac) << '\n'
        << "SelfOnly=0\nOverrideUIDCheck=0\nRemoteGateway=0\nSoftId=0\nTXHang=5\n\n"
        << "[P25 Network]\n"
        << "Enable=" << (s.p25_enabled ? 1 : 0) << '\n'
        << "LocalAddress=127.0.0.1\nLocalPort=32010\nGatewayAddress=127.0.0.1\nGatewayPort=42020\nDebug=0\n\n"
        // POCSAG pages from DAPNET, through the DAPNETGateway the app runs
        << "[POCSAG]\n"
        << "Enable=" << (s.pocsag_enabled ? 1 : 0) << '\n'
        << "Frequency=" << s.pocsag_frequency_hz << "\n\n"
        << "[POCSAG Network]\n"
        << "Enable=" << (s.pocsag_enabled ? 1 : 0) << '\n'
        << "LocalAddress=127.0.0.1\nLocalPort=3800\nGatewayAddress=127.0.0.1\nGatewayPort=4800\nDebug=0\n\n"
        << "[Lock File]\nEnable=0\n\n"
        << "[Remote Control]\nEnable=0\n";
    return write_file(path, ini.str(), error);
}

bool write_p25_gateway_ini(const std::string& path, const Settings& s, const P25Files& f, std::string& error) {
    const Radio radio = active_radio(s);
    std::ostringstream ini;
    ini << "# Written by CardSpot each time P25 starts. Edit the settings in the app instead.\n"
        << "[General]\n"
        << "Callsign=" << s.callsign << '\n'
        << "RptAddress=127.0.0.1\nRptPort=32010\nLocalPort=42020\nDebug=0\nDaemon=0\n\n"
        << "[Info]\n"
        << "RXFrequency=" << radio.rx_hz << '\n'
        << "TXFrequency=" << radio.tx_hz << '\n'
        << "Latitude=0.0\nLongitude=0.0\nHeight=0\n\n"
        << "[APRS]\nEnable=0\n\n"
        << "[Id Lookup]\n"
        << "Name=" << f.id_file << '\n'
        << "Time=24\n\n"
        << "[Voice]\n"
        << "Enabled=1\nLanguage=en_GB\n"
        << "Directory=" << f.audio_dir << '\n'
        << "AnnounceStatic=1\n\n"
        << "[Log]\n"
        << "DisplayLevel=" << (std::getenv("CARDSPOT_DEBUG") ? 1 : 0) << '\n'
        << "MQTTLevel=1\n\n"
        << "[MQTT]\nAddress=127.0.0.1\nPort=1883\nKeepalive=60\nAuth=0\nUsername=\nPassword=\nName=cardspot-p25\n\n"
        << "[Network]\n"
        << "Port=42010\n"
        << "HostsFile1=" << f.hosts_json << '\n'
        << "HostsFile2=" << f.private_hosts << '\n'
        << "ReloadTime=60\n"
        << "ParrotAddress=127.0.0.1\nParrotPort=42011\n"
        << "P252DMRAddress=127.0.0.1\nP252DMRPort=0\n"
        << "Static=" << (s.p25_talkgroup ? std::to_string(s.p25_talkgroup) : std::string()) << '\n'
        << "RFHangTime=120\nNetHangTime=60\nDebug=0\n\n"
        << "[GPSD]\nEnable=0\n\n"
        << "[Remote Commands]\nEnable=0\n";
    return write_file(path, ini.str(), error);
}

bool write_dapnet_gateway_ini(const std::string& path, const Settings& s, std::string& error) {
    // DAPNET knows transmitters by their callsign in lower case.
    std::string callsign = s.callsign;
    for (auto& c : callsign) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::ostringstream ini;
    ini << "# Written by CardSpot each time POCSAG starts. Edit the settings in the app instead.\n"
        << "[General]\n"
        << "Callsign=" << callsign << '\n'
        << "RptAddress=127.0.0.1\nRptPort=3800\nLocalAddress=127.0.0.1\nLocalPort=4800\nDaemon=0\n\n"
        << "[Log]\n"
        << "DisplayLevel=" << (std::getenv("CARDSPOT_DEBUG") ? 1 : 0) << '\n'
        << "MQTTLevel=1\n\n"
        << "[MQTT]\nAddress=127.0.0.1\nPort=1883\nKeepalive=60\nAuth=0\nUsername=\nPassword=\nName=cardspot-dapnet\n\n"
        << "[DAPNET]\n"
        << "Address=" << s.dapnet_server << '\n'
        << "Port=" << s.dapnet_port << '\n'
        << "AuthKey=" << s.dapnet_auth_key << '\n'
        << "Debug=0\n";
    return write_file(path, ini.str(), error);
}

} // namespace hotspot
