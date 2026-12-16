/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "settings_screen.h"

#include "screen_util.h"

namespace screen {
namespace {

constexpr int32_t kRowHeight = 19;
constexpr int32_t kTop = 2;

} // namespace

SettingsScreen::SettingsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void SettingsScreen::build_content(lv_obj_t* content) {
    auto& vm = view_model();
    auto* dark = vm.dark_mode_subject();
    const auto* font = ui_font(assets(), 12);
    const auto* bold = ui_font(assets(), 12, true);

    // The highlight behind the selected row; outlined while typing.
    auto* highlight = lv_obj_create(content);
    lv_obj_remove_style_all(highlight);
    lv_obj_set_size(highlight, 312, kRowHeight);
    lv_obj_set_pos(highlight, 4, kTop);
    lv_obj_set_style_radius(highlight, 4, 0);
    lv_obj_set_style_bg_opa(highlight, LV_OPA_20, 0);
    lv_obj_set_style_border_width(highlight, 0, 0);
    reactive::observe_obj(highlight, dark, [](lv_observer_t* observer, lv_subject_t* subject) {
        auto* obj = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
        const auto colour = view::palette(lv_subject_get_int(subject) != 0).primary;
        lv_obj_set_style_bg_color(obj, colour, 0);
        lv_obj_set_style_border_color(obj, colour, 0);
    });
    reactive::observe_obj(highlight, vm.setting_selected_subject(), [](lv_observer_t* observer, lv_subject_t* subject) {
        auto* obj = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
        lv_obj_set_y(obj, kTop + lv_subject_get_int(subject) * kRowHeight);
    });
    reactive::observe_obj(highlight, vm.setting_editing_subject(), [](lv_observer_t* observer, lv_subject_t* subject) {
        auto* obj = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
        lv_obj_set_style_border_width(obj, lv_subject_get_int(subject) ? 1 : 0, 0);
    });

    for (int row = 0; row < viewmodel::BaseViewModel::kSettingRows; ++row) {
        const int32_t y = kTop + 2 + row * kRowHeight;
        auto* title = ui_label(content, dark, font, 12, y, 96);
        lv_label_bind_text(title, vm.setting_title_subject(row), nullptr);
        ui_dim(title, dark);
        auto* value = ui_label(content, dark, bold, 110, y, 202);
        lv_label_bind_text(value, vm.setting_value_subject(row), nullptr);
    }

    const int32_t footer = kTop + viewmodel::BaseViewModel::kSettingRows * kRowHeight + 6;
    auto* hint = ui_label(content, dark, ui_font(assets(), 10), 10, footer, 254);
    lv_label_bind_text(hint, vm.setting_hint_subject(), nullptr);
    ui_dim(hint, dark);
    auto* position = ui_label(content, dark, ui_font(assets(), 10), 264, footer, 48);
    lv_label_bind_text(position, vm.setting_position_subject(), nullptr);
    lv_obj_set_style_text_align(position, LV_TEXT_ALIGN_RIGHT, 0);
    ui_dim(position, dark);
}

} // namespace screen
