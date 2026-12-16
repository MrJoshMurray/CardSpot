/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "log_screen.h"

#include "screen_util.h"

namespace screen {

LogScreen::LogScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void LogScreen::build_content(lv_obj_t* content) {
    auto& vm = view_model();
    auto* log = ui_label(content, vm.dark_mode_subject(), ui_font(assets(), 10), 6, 2, 308);
    lv_label_set_long_mode(log, LV_LABEL_LONG_CLIP);
    lv_obj_set_height(log, 106);   // nine lines
    lv_label_bind_text(log, vm.log_subject(), nullptr);
}

} // namespace screen
