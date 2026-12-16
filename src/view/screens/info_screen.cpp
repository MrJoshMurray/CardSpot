/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "info_screen.h"

#include "screen_util.h"

namespace screen {

InfoScreen::InfoScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void InfoScreen::build_content(lv_obj_t* content) {
    auto& vm = view_model();
    auto* dark = vm.dark_mode_subject();
    const auto* font = ui_font(assets(), 12);
    for (int row = 0; row < viewmodel::BaseViewModel::kInfoRows; ++row) {
        const int32_t y = 3 + row * 17;
        auto* title = ui_label(content, dark, font, 10, y, 68);
        lv_label_bind_text(title, vm.info_title_subject(row), nullptr);
        ui_dim(title, dark);
        auto* value = ui_label(content, dark, font, 80, y, 234);
        lv_label_bind_text(value, vm.info_value_subject(row), nullptr);
    }
}

} // namespace screen
