/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "p25_talkgroups.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <map>
#include <sstream>

namespace model {

std::vector<P25Talkgroup> load_p25_talkgroups(const std::string& hosts_json, const std::string& private_hosts) {
    std::map<uint32_t, std::string> found;
    found[10] = "Parrot (echo test)";

    if (!hosts_json.empty()) {
        std::ifstream in(hosts_json);
        const auto root = nlohmann::json::parse(in, nullptr, false);
        if (root.is_object() && root.contains("reflectors") && root["reflectors"].is_array()) {
            for (const auto& item : root["reflectors"]) {
                if (!item.is_object() || !item.contains("designator") || !item["designator"].is_number_unsigned()) {
                    continue;
                }
                const auto number = item["designator"].get<uint32_t>();
                if (number == 0 || number > 65535) continue;
                auto text = [&](const char* key) {
                    return item.contains(key) && item[key].is_string() ? item[key].get<std::string>() : std::string();
                };
                std::string label = text("name");
                if (label.empty()) label = text("dns");
                if (label.empty()) label = text("ipv4");
                const std::string country = text("country");
                if (!country.empty()) label += label.empty() ? country : " (" + country + ")";
                found[number] = label;
            }
        }
    }

    if (!private_hosts.empty()) {
        std::ifstream in(private_hosts);
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream fields(line);
            unsigned long number = 0;
            std::string address;
            if (fields >> number >> address && number > 0 && number <= 65535) {
                found[static_cast<uint32_t>(number)] = address + " (private)";
            }
        }
    }

    std::vector<P25Talkgroup> list;
    list.reserve(found.size());
    for (auto& [number, label] : found) list.push_back({number, std::move(label)});
    return list;
}

} // namespace model
