/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <string>

namespace hotspot {

// The ESP32-S3 bridge has a text settings console on its serial port while no host owns the modem (that is,
// before MMDVMHost opens the port and sends its first frame). These talk to it.

// Asks the bridge on this port for one setting ("get <key>"). Returns false when nothing answered (not a
// bridge, older firmware without that setting, or the modem already in use).
bool bridge_get(const std::string& port, const std::string& key, std::string& value, int timeout_ms = 600);

// Sets one setting ("set <key> <value>"), but only when it differs, so the bridge's flash isn't rewritten on
// every start. Returns an empty string on success, otherwise why not.
std::string bridge_set(const std::string& port, const std::string& key, const std::string& value);

} // namespace hotspot
