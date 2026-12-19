/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <string>

namespace model {

struct CallsignCountry {
    const char* flag{nullptr};   // file name under images/flags, without ".png"
    const char* name{nullptr};   // short, e.g. "Scotland", "USA"
};

// The country or territory a callsign belongs to, from its ITU prefix: the UK's nations and Crown dependencies
// by their second letter (GM, MW, 2I, ...). A portable prefix wins ("F/M0ABC", "M0ABC/EA8"). Empty (null flag)
// for something that is not a callsign, such as a bare DMR ID.
CallsignCountry callsign_country(const std::string& callsign);

} // namespace model
