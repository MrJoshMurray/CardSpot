/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <string>

namespace platform {

// The LCD backlight, through /sys/class/backlight. Dimming remembers the brightness it found and puts it back
// on wake and when the app exits. Does nothing if there is no backlight device or it can't be written.
class Backlight {
public:
    Backlight();
    ~Backlight();

    Backlight(const Backlight&) = delete;
    Backlight& operator=(const Backlight&) = delete;

    bool available() const { return !brightness_path_.empty(); }
    bool dimmed() const { return dimmed_; }
    void dim();
    void wake();

private:
    std::string brightness_path_;
    int max_brightness_{0};
    int saved_{-1};
    bool dimmed_{false};
};

} // namespace platform
