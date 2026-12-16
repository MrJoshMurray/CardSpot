/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "status_screen.h"

#include "screen_util.h"

namespace screen {
namespace {

lv_color_t dot_colour(int32_t state) {
    switch (state) {
        case 1: return lv_color_hex(0xe0a020);   // amber
        case 2: return lv_color_hex(0x22b573);   // green
        case 3: return lv_color_hex(0xe05050);   // red
        default: return lv_color_hex(0x7a7a7a);  // grey
    }
}

lv_obj_t* make_dot(lv_obj_t* parent, int32_t x, int32_t y, lv_subject_t* state) {
    auto* dot = lv_obj_create(parent);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 9, 9);
    lv_obj_set_pos(dot, x, y);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    reactive::observe_obj(dot, state, [](lv_observer_t* observer, lv_subject_t* subject) {
        auto* obj = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
        lv_obj_set_style_bg_color(obj, dot_colour(lv_subject_get_int(subject)), 0);
    });
    return dot;
}

} // namespace

StatusScreen::StatusScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void StatusScreen::build_content(lv_obj_t* content) {
    auto& vm = view_model();
    auto* dark = vm.dark_mode_subject();
    const auto* small = ui_font(assets(), 12);
    const auto* small_bold = ui_font(assets(), 12, true);

    // Modem and network lights, and the channel.
    make_dot(content, 10, 6, vm.modem_dot_subject());
    ui_label(content, dark, small, 23, 2, 60, "Modem");
    make_dot(content, 84, 6, vm.net_dot_subject());
    ui_label(content, dark, small, 97, 2, 70, "Network");
    auto* slot = ui_label(content, dark, small, 170, 2, 142);
    lv_label_bind_text(slot, vm.slot_chip_subject(), nullptr);
    lv_obj_set_style_text_align(slot, LV_TEXT_ALIGN_RIGHT, 0);
    ui_dim(slot, dark);

    // The call panel.
    auto* card = lv_obj_create(content);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, 308, 44);
    lv_obj_set_pos(card, 6, 18);
    lv_obj_set_style_radius(card, 6, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    reactive::bind_theme(card, dark, reactive::ThemeRole::Button);

    auto* accent = lv_obj_create(card);
    lv_obj_remove_style_all(accent);
    lv_obj_set_size(accent, 4, 44);
    lv_obj_set_pos(accent, 0, 0);
    lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(accent, 2, 0);
    reactive::observe_obj(accent, vm.call_tone_subject(), [](lv_observer_t* observer, lv_subject_t* subject) {
        auto* obj = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
        lv_color_t colour = lv_color_hex(0x7a7a7a);
        switch (lv_subject_get_int(subject)) {
            case 1: colour = lv_color_hex(0x2f8fe0); break;   // network: blue
            case 2: colour = lv_color_hex(0x22b573); break;   // your radio: green
            case 3: colour = lv_color_hex(0xe0a020); break;   // problem: amber
            default: break;
        }
        lv_obj_set_style_bg_color(obj, colour, 0);
    });

    auto* main = ui_label(card, dark, ui_font(assets(), 20, true), 12, 1, 222);
    lv_label_bind_text(main, vm.call_main_subject(), nullptr);
    auto* time = ui_label(card, dark, ui_font(assets(), 16), 222, 4, 74);
    lv_label_bind_text(time, vm.call_time_subject(), nullptr);
    lv_obj_set_style_text_align(time, LV_TEXT_ALIGN_RIGHT, 0);
    auto* sub = ui_label(card, dark, small, 12, 25, 290);
    lv_label_bind_text(sub, vm.call_sub_subject(), nullptr);
    ui_dim(sub, dark);

    // Last heard.
    for (int row = 0; row < viewmodel::BaseViewModel::kHeardRows; ++row) {
        const int32_t y = 65 + row * 14;
        auto* src = ui_label(content, dark, small_bold, 10, y, 82);
        lv_label_bind_text(src, vm.heard_src_subject(row), nullptr);
        auto* info = ui_label(content, dark, small, 94, y, 168);
        lv_label_bind_text(info, vm.heard_info_subject(row), nullptr);
        ui_dim(info, dark);
        auto* when = ui_label(content, dark, small, 262, y, 50);
        lv_label_bind_text(when, vm.heard_when_subject(row), nullptr);
        lv_obj_set_style_text_align(when, LV_TEXT_ALIGN_RIGHT, 0);
        ui_dim(when, dark);
    }
    auto* empty = ui_label(content, dark, small, 10, 68, 300);
    lv_label_bind_text(empty, vm.heard_empty_subject(), nullptr);
    ui_dim(empty, dark);
}

} // namespace screen
