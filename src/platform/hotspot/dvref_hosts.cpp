/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "dvref_hosts.h"

#include "curl_fetch.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>


#ifndef CARDSPOT_VERSION
#define CARDSPOT_VERSION "0.1.0"
#endif

namespace hotspot {
namespace {

constexpr const char* kUrl = "https://dvref.com/api/v2/p25/reflectors/";
constexpr const char* kContact = "https://github.com/MrJoshMurray/CardSpot";
constexpr long kAfterSuccess = 24 * 3600;
constexpr long kAfterFailure = 6 * 3600;

long now_seconds() {
    return static_cast<long>(std::time(nullptr));
}

long read_next_attempt(const std::string& path) {
    std::ifstream in(path);
    long next = 0;
    in >> next;
    return in ? next : 0;
}

void write_next_attempt(const std::string& path, long next) {
    std::ofstream(path) << next << "\n";
}

std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}


// Retry-After from the response headers, in seconds; 0 if there is none.
long retry_after(const std::string& headers_path) {
    std::ifstream in(headers_path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.size() > 12) {
            std::string name = line.substr(0, 12);
            for (auto& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (name == "retry-after:") return std::atol(line.c_str() + 12);
        }
    }
    return 0;
}

// DVRef wraps the list as {"data": {"reflectors": [...]}, "_dvref_metadata": ...}; P25Gateway reads
// {"reflectors": [...]} and needs a designator, a port and an address in each. Entries with only a DNS name get
// it as their address (P25Gateway resolves names). The licence and attribution are kept with the list (CC BY 4.0).
bool convert(const std::string& text, std::string& out, size_t& count, std::string& error) {
    const auto root = nlohmann::json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        error = "not JSON";
        return false;
    }
    const auto data = root.find("data");
    if (data == root.end() || !data->is_object() || !data->contains("reflectors") ||
        !(*data)["reflectors"].is_array()) {
        error = "no reflector list";
        return false;
    }

    nlohmann::json reflectors = nlohmann::json::array();
    for (const auto& item : (*data)["reflectors"]) {
        if (!item.is_object()) continue;
        const auto designator = item.find("designator");
        const auto port = item.find("port");
        if (designator == item.end() || !designator->is_number_unsigned() || port == item.end() ||
            !port->is_number_unsigned()) {
            continue;
        }
        auto text_or_null = [&](const char* key) -> nlohmann::json {
            const auto value = item.find(key);
            return (value != item.end() && value->is_string() && !value->get<std::string>().empty())
                       ? *value
                       : nlohmann::json();
        };
        nlohmann::json ipv4 = text_or_null("ipv4");
        const nlohmann::json ipv6 = text_or_null("ipv6");
        if (ipv4.is_null()) ipv4 = text_or_null("dns");
        if (ipv4.is_null() && ipv6.is_null()) continue;

        nlohmann::json entry = {{"designator", *designator}, {"port", *port}, {"ipv4", ipv4}, {"ipv6", ipv6}};
        for (const char* key : {"name", "dns", "country"}) {
            if (item.contains(key)) entry[key] = item[key];
        }
        reflectors.push_back(std::move(entry));
    }
    if (reflectors.empty()) {
        error = "the list was empty";
        return false;
    }

    nlohmann::json result = {{"reflectors", reflectors}};
    if (root.contains("_dvref_metadata")) result["_dvref_metadata"] = root["_dvref_metadata"];
    if (root.contains("generated_at")) result["generated_at"] = root["generated_at"];
    out = result.dump(1) + "\n";
    count = reflectors.size();
    return true;
}

} // namespace

void refresh_dvref_p25_hosts(const std::string& hosts_json, const std::string& callsign,
                             const std::atomic<bool>& stop, const std::function<void(const std::string&)>& log) {
#ifdef _WIN32
    (void)hosts_json;
    (void)callsign;
    (void)stop;
    (void)log;
#else
    const std::string next_path = hosts_json + ".next";
    const long now = now_seconds();
    if (now < read_next_attempt(next_path)) return;
    if (callsign.empty()) {
        log("DVRef: set your callsign to download the P25 reflector list");
        return;
    }

    const std::string body_path = hosts_json + ".download";
    const std::string headers_path = hosts_json + ".headers";
    log("DVRef: downloading the P25 reflector list");
    const std::vector<std::string> headers = {std::string("User-Agent: CardSpot/") + CARDSPOT_VERSION,
                                              "X-DVRef-Callsign: " + callsign,
                                              std::string("X-DVRef-Contact: ") + kContact,
                                              "Accept: application/json"};
    const int code = curl_fetch(kUrl, headers, body_path, headers_path, 30, stop);
    if (stop) return;

    long next = now + kAfterFailure;
    if (code == 200) {
        std::string json;
        std::string error;
        size_t count = 0;
        if (convert(read_file(body_path), json, count, error)) {
            const std::string temp = hosts_json + ".new";
            std::ofstream(temp, std::ios::binary) << json;
            std::error_code ec;
            std::filesystem::rename(temp, hosts_json, ec);
            if (ec) {
                log("DVRef: could not save P25Hosts.json: " + ec.message());
            } else {
                log("DVRef: saved " + std::to_string(count) + " P25 reflectors");
                next = now + kAfterSuccess;
            }
        } else {
            log("DVRef: unusable P25 list (" + error + "); keeping the old one");
        }
    } else if (code == 429) {
        const long wait = retry_after(headers_path);
        if (wait > 0) next = now + wait + 60;
        log("DVRef: asked to wait before downloading again; keeping the old list");
    } else if (code == 0) {
        log("DVRef: download failed (no network, or curl missing); keeping the old list");
    } else {
        std::string detail;
        const auto body = nlohmann::json::parse(read_file(body_path), nullptr, false);
        if (body.is_object()) {
            for (const auto& [key, value] : body.items()) {
                if (value.is_string()) {
                    detail = ": " + value.get<std::string>();
                    break;
                }
            }
        }
        log("DVRef: HTTP " + std::to_string(code) + detail + "; keeping the old list");
    }
    write_next_attempt(next_path, next);

    std::error_code ec;
    std::filesystem::remove(body_path, ec);
    std::filesystem::remove(headers_path, ec);
#endif
}

} // namespace hotspot
