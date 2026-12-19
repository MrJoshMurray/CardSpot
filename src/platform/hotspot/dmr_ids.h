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

// Keeps DMRIds.dat (the DMR ID to callsign list that MMDVMHost and P25Gateway use to show who is talking) up to
// date from Pi-Star's daily copy of the RadioID database, already in the "id<TAB>callsign<TAB>name" form they read.
//
// Fetches at most once a day after a success and waits six hours after a failure, remembering when it may try
// next in "<id_file>.next". The file is replaced only by a list that looks right (tens of thousands of IDs), so a
// failed or truncated download keeps the last one. MMDVMHost and P25Gateway reread the file every 24 hours, and on
// every restart (the M key, or saving settings).
//
// Blocks while curl runs (120 s at most); returns early, killing curl, once `stop` is set.
// `log` gets one line per attempt, for the app's log.
void refresh_dmr_ids(const std::string& id_file, const std::atomic<bool>& stop,
                     const std::function<void(const std::string&)>& log);

// Checks a downloaded ID list: how many entries it has, or 0 if it does not look like one.
size_t count_dmr_ids(const std::string& path);

// One line for the log and the Info page: "320115 IDs, 19-Dec-2026" (the date the file was saved), or "" if the
// file is missing.
std::string describe_dmr_ids(const std::string& path);

} // namespace hotspot
