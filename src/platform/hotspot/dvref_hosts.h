/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <atomic>
#include <functional>
#include <string>

namespace hotspot {

// Keeps P25Hosts.json up to date from DVRef's public P25 reflector list (https://dvref.com/docs/api-guide/).
//
// DVRef lets an anonymous client fetch each list once every six hours per IP address, and asks for a software
// User-Agent plus X-DVRef-Callsign and X-DVRef-Contact headers. This fetches at most once a day after a success,
// waits six hours after a failure (or as long as a 429's Retry-After says), and remembers when it may try next in
// "<hosts_json>.next". The file is replaced only by a good list, so a failed fetch keeps the last one.
//
// Blocks while curl runs (30 s at most); returns early, killing curl, once `stop` is set.
// `log` gets one line per attempt, for the app's log.
void refresh_dvref_p25_hosts(const std::string& hosts_json, const std::string& callsign,
                             const std::atomic<bool>& stop, const std::function<void(const std::string&)>& log);

} // namespace hotspot
