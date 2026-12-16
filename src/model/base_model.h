/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "settings_form.h"

namespace model {

enum class AppPage {
    Status = 0,
    Log = 1,
    Info = 2,
    Settings = 3,
};

class BaseModel {
public:
    const char* app_title() const { return "DMR Hotspot"; }

    bool dark_mode() const { return dark_mode_; }
    void set_dark_mode(bool enabled) { dark_mode_ = enabled; }
    void toggle_dark_mode() { dark_mode_ = !dark_mode_; }

    AppPage current_page() const { return current_page_; }
    void set_current_page(AppPage page) { current_page_ = page; }

    SettingsForm& form() { return form_; }
    const SettingsForm& form() const { return form_; }

    int log_scroll() const { return log_scroll_; }
    void set_log_scroll(int lines) { log_scroll_ = lines < 0 ? 0 : lines; }

private:
    bool dark_mode_ = true;
    AppPage current_page_ = AppPage::Status;
    SettingsForm form_;
    int log_scroll_ = 0;   // lines back from the newest
};

} // namespace model
