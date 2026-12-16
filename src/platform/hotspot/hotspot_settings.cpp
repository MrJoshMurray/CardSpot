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
    }
    return true;
}

bool save_settings(const std::string& path, const Settings& s, std::string& error) {
    std::ostringstream out;
    out << "# DMR Hotspot settings (written by the app)\n"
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
        << "tx_level=" << s.tx_level << '\n';
    return write_file(path, out.str(), error);
}

std::string validate(const Settings& s) {
    if (s.callsign.size() < 3) return "Set your callsign";
    if (s.dmr_id < 100000 || s.dmr_id > 9999999) return "Set your DMR ID";
    if (s.server.empty()) return "Set the network server";
    if (s.password.empty()) return "Set the network password";
    if (s.rx_frequency_hz < 100000000 || s.tx_frequency_hz < 100000000) return "Set the frequencies";
    if (s.duplex && s.rx_frequency_hz == s.tx_frequency_hz) return "Duplex needs split RX/TX";
    return {};
}

uint32_t login_id(const Settings& s) {
    if (s.essid > 0 && s.essid < 100) return s.dmr_id * 100U + static_cast<uint32_t>(s.essid);
    return s.dmr_id;
}

bool write_ini(const std::string& path, const Settings& s, const std::string& modem_port,
               const std::string& id_file, std::string& error) {
    std::ostringstream ini;
    ini << "# Written by DMR Hotspot each time the hotspot starts. Edit the settings in the app instead.\n"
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
        // DMR_HOTSPOT_DEBUG=1 also prints MMDVMHost's log on stdout, for running the app from a terminal.
        << "DisplayLevel=" << (std::getenv("DMR_HOTSPOT_DEBUG") ? 1 : 0) << "\n\n"
        << "[MQTT]\n"
        << "Host=127.0.0.1\nPort=1883\nAuth=0\nUsername=\nPassword=\nKeepalive=60\nName=dmr-hotspot\n\n"
        << "[CW Id]\nEnable=0\nTime=10\n\n"
        << "[DMR Id Lookup]\n"
        << "File=" << id_file << '\n'
        << "Time=24\n\n"
        << "[Modem]\n"
        << "Protocol=uart\n"
        << "UARTPort=" << modem_port << '\n'
        << "UARTSpeed=115200\n"
        << "RXFrequency=" << s.rx_frequency_hz << '\n'
        << "TXFrequency=" << s.tx_frequency_hz << '\n'
        << "TXInvert=1\nRXInvert=0\nPTTInvert=0\nTXDelay=100\n"
        << "RXOffset=" << s.rx_offset_hz << '\n'
        << "TXOffset=" << s.tx_offset_hz << '\n'
        << "DMRDelay=0\nRXLevel=50\n"
        << "TXLevel=" << s.tx_level << '\n'
        << "RXDCOffset=0\nTXDCOffset=0\nRFLevel=100\n"
        << "RSSIMappingFile=\nUseCOSAsLockout=0\nTrace=0\nDebug=0\n\n"
        << "[Transparent Data]\nEnable=0\n\n"
        << "[DMR]\n"
        << "Enable=1\n"
        << "Id=" << login_id(s) << '\n'
        << "Beacons=0\nBeaconInterval=60\nBeaconDuration=3\n"
        << "ColorCode=" << s.color_code << '\n'
        << "SelfOnly=0\nEmbeddedLCOnly=1\nDumpTAData=0\nCallHang=3\nTXHang=4\nProtect=0\n\n"
        << "[DMR Trunking]\nEnable=0\n\n"
        << "[DMR Network]\n"
        << "Enable=1\n"
        << "LocalAddress=0.0.0.0\n"
        << "LocalPort=62032\n"
        << "GatewayAddress=" << s.server << '\n'
        << "GatewayPort=" << s.port << '\n'
        << "Jitter=360\n"
        // A simplex hotspot only uses slot 2; a duplex one uses both.
        << "Slot1=" << (s.duplex ? 1 : 0) << '\n'
        << "Slot2=1\n"
        << "Debug=0\n\n"
        << "[Lock File]\nEnable=0\n\n"
        << "[Remote Control]\nEnable=0\n";
    return write_file(path, ini.str(), error);
}

} // namespace hotspot
