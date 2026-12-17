/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace model {

struct P25Talkgroup {
    uint32_t number;
    std::string label;   // the reflector's name and country, or its address
};

// The talkgroups P25Gateway can link to: the reflectors in P25Hosts.json (as downloaded from DVRef) and
// P25HostsPrivate.txt, and the parrot on 10. Sorted by number, one entry per number; private entries win.
std::vector<P25Talkgroup> load_p25_talkgroups(const std::string& hosts_json, const std::string& private_hosts);

} // namespace model
