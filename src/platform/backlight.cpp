/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "backlight.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace platform {
namespace {

int read_int(const std::filesystem::path& path) {
    std::ifstream file(path);
    int value = -1;
    if (!(file >> value)) return -1;
    return value;
}

bool write_int(const std::string& path, int value) {
    std::ofstream file(path);
    if (!file) return false;
    file << value << '\n';
    return static_cast<bool>(file.flush());
}

} // namespace

Backlight::Backlight() {
#if !USE_DESKTOP
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/backlight", ec)) {
        const auto brightness = entry.path() / "brightness";
        const int max = read_int(entry.path() / "max_brightness");
        if (max <= 0 || read_int(brightness) < 0) continue;
        brightness_path_ = brightness.string();
        max_brightness_ = max;
        break;
    }
#endif
}

Backlight::~Backlight() { wake(); }

void Backlight::dim() {
    if (dimmed_ || !available()) return;
    saved_ = read_int(brightness_path_);
    if (saved_ <= 0) return;   // already off or unreadable: leave it alone
    // About a tenth of full brightness, still readable in a dim room.
    const int level = std::clamp(max_brightness_ / 10, 1, saved_);
    if (!write_int(brightness_path_, level)) return;   // no permission: see 99-cardspot.rules
    dimmed_ = true;
}

void Backlight::wake() {
    if (!dimmed_) return;
    dimmed_ = false;
    if (saved_ > 0) write_int(brightness_path_, saved_);
}

} // namespace platform
