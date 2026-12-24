/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "dmr_ids.h"

#include "curl_fetch.h"

#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <vector>

#include <sys/stat.h>

#ifndef CARDSPOT_VERSION
#define CARDSPOT_VERSION "0.2.0"
#endif

namespace hotspot {
namespace {

constexpr const char* kUrl = "https://www.pistar.uk/downloads/DMRIds.dat";
constexpr long kAfterSuccess = 24 * 3600;
constexpr long kAfterFailure = 6 * 3600;
// The real list has hundreds of thousands of entries; anything much shorter is an error page or a cut-off file.
constexpr size_t kMinimumIds = 50000;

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

// "1234567<TAB or space>CALL..." with a 7-digit-or-so ID and a callsign that starts with a letter or digit.
bool looks_like_entry(const std::string& line) {
    size_t i = 0;
    while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i]))) ++i;
    if (i == 0 || i > 8 || i >= line.size() || (line[i] != '\t' && line[i] != ' ')) return false;
    while (i < line.size() && (line[i] == '\t' || line[i] == ' ')) ++i;
    return i < line.size() && std::isalnum(static_cast<unsigned char>(line[i]));
}

} // namespace

size_t count_dmr_ids(const std::string& path) {
    std::ifstream in(path);
    if (!in) return 0;
    size_t good = 0;
    size_t bad = 0;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (looks_like_entry(line)) ++good;
        else ++bad;
    }
    // A few odd lines are normal in the real list; mostly odd lines mean it is not an ID list at all.
    return bad > good / 100 + 10 ? 0 : good;
}

std::string describe_dmr_ids(const std::string& path) {
    struct stat info {};
    if (stat(path.c_str(), &info) != 0) return {};
    const size_t count = count_dmr_ids(path);
    char date[24] = {};
    const std::time_t saved = info.st_mtime;
    std::tm local {};
    localtime_r(&saved, &local);
    std::strftime(date, sizeof(date), "%d-%b-%Y", &local);
    return std::to_string(count) + " IDs, " + date;
}

void refresh_dmr_ids(const std::string& id_file, const std::atomic<bool>& stop,
                     const std::function<void(const std::string&)>& log) {
    const std::string next_path = id_file + ".next";
    const long now = now_seconds();
    if (now < read_next_attempt(next_path)) return;

    const std::string body_path = id_file + ".download";
    log("DMR IDs: downloading the callsign list");
    const std::vector<std::string> headers = {std::string("User-Agent: CardSpot/") + CARDSPOT_VERSION};
    const int code = curl_fetch(kUrl, headers, body_path, std::string(), 120, stop);
    if (stop) {
        std::error_code ec;
        std::filesystem::remove(body_path, ec);
        return;
    }

    long next = now + kAfterFailure;
    if (code == 200) {
        const size_t count = count_dmr_ids(body_path);
        if (count >= kMinimumIds) {
            std::error_code ec;
            std::filesystem::rename(body_path, id_file, ec);
            if (ec) {
                log("DMR IDs: could not save DMRIds.dat: " + ec.message());
            } else {
                log("DMR IDs: saved " + std::to_string(count) + " callsigns");
                next = now + kAfterSuccess;
            }
        } else {
            log("DMR IDs: the download did not look like an ID list; keeping the old one");
        }
    } else if (code == 0) {
        log("DMR IDs: download failed (no network, or curl missing); keeping the old list");
    } else {
        log("DMR IDs: HTTP " + std::to_string(code) + "; keeping the old list");
    }
    write_next_attempt(next_path, next);

    std::error_code ec;
    std::filesystem::remove(body_path, ec);
}

} // namespace hotspot
