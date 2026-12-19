/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "callsign_country.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <vector>

namespace model {
namespace {

struct Entry {
    const char* prefix;
    const char* flag;
    const char* name;
};

constexpr Entry kTable[] = {
#include "callsign_country_table.inc"
};

bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_letter(char c) { return c >= 'A' && c <= 'Z'; }

// The longest prefix in the table that the text starts with.
const Entry* longest_match(const std::string& text) {
    for (size_t len = std::min<size_t>(text.size(), 4); len > 0; --len) {
        const std::string key = text.substr(0, len);
        const auto* it = std::lower_bound(std::begin(kTable), std::end(kTable), key,
                                          [](const Entry& e, const std::string& k) { return k.compare(e.prefix) > 0; });
        if (it != std::end(kTable) && key == it->prefix) return it;
    }
    return nullptr;
}

// A callsign has letters and a digit, and doesn't end in a digit (that would be a DMR ID or a prefix like "EA8").
bool looks_like_callsign(const std::string& s) {
    if (s.size() < 3 || is_digit(s.back())) return false;
    bool digit = false, letter = false;
    for (char c : s) {
        if (is_digit(c)) digit = true;
        else if (is_letter(c)) letter = true;
        else return false;
    }
    return digit && letter;
}

// "/P", "/M", "/MM" and the like say how the station is operating, not where.
bool is_operating_suffix(const std::string& s) {
    static const char* const kSuffixes[] = {"P", "M", "MM", "AM", "A", "B", "R", "T", "QRP", "LH", "J"};
    for (const char* suffix : kSuffixes) {
        if (s == suffix) return true;
    }
    return false;
}

} // namespace

CallsignCountry callsign_country(const std::string& callsign) {
    std::string text;
    for (char c : callsign) {
        if (c == ' ') continue;
        text += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }

    std::vector<std::string> parts;
    for (size_t start = 0; start <= text.size();) {
        const size_t slash = std::min(text.find('/', start), text.size());
        if (slash > start) parts.push_back(text.substr(start, slash - start));
        start = slash + 1;
    }

    std::string base;
    for (const auto& part : parts) {
        if (looks_like_callsign(part) && part.size() > base.size()) base = part;
    }
    if (base.empty()) return {};

    // A short part that isn't the callsign or an operating suffix is a prefix for where it's operating from.
    for (const auto& part : parts) {
        if (part == base || part.size() > 4 || is_operating_suffix(part)) continue;
        if (const Entry* e = longest_match(part)) return {e->flag, e->name};
    }
    if (const Entry* e = longest_match(base)) return {e->flag, e->name};
    return {};
}

} // namespace model
