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
    // The device's Noto font has tall line spacing (14 px at this size), so only seven lines would fit and the newest
    // would be cut off. Its letters need far less, so set the pitch to share the page between all the lines.
    constexpr int32_t kContentHeight = view::kScreenHeight - view::kTitleBarHeight - view::kNavBarHeight;
    constexpr int32_t kLinePitch = kContentHeight / viewmodel::BaseViewModel::kLogLines;
    const auto* font = ui_font(assets(), 10);
    auto* log = ui_label(content, vm.dark_mode_subject(), font, 6, 0, 308);
    lv_label_set_long_mode(log, LV_LABEL_LONG_CLIP);
    lv_obj_set_height(log, kContentHeight);
    lv_obj_set_style_text_line_space(log, kLinePitch - lv_font_get_line_height(font), 0);
    lv_label_bind_text(log, vm.log_subject(), nullptr);
}

} // namespace screen
