/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "status_screen.h"

#include "screen_util.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <string>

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
    lv_obj_set_width(main, LV_SIZE_CONTENT);   // so the flag and country can follow the callsign
    lv_obj_set_style_max_width(main, 222, 0);
    lv_label_bind_text(main, vm.call_main_subject(), nullptr);

    // The caller's flag and country, between the callsign and the time.
    auto* flag = lv_image_create(card);
    lv_obj_add_flag(flag, LV_OBJ_FLAG_HIDDEN);
    auto* country = ui_label(card, dark, ui_font(assets(), 14), 0, 6, 100);
    lv_label_bind_text(country, vm.call_country_subject(), nullptr);
    ui_dim(country, dark);
    struct CountryRow {
        lv_obj_t* main;
        lv_obj_t* flag;
        lv_obj_t* country;
        app::AssetManager* assets;
    };
    auto* row = new CountryRow{main, flag, country, &assets()};
    lv_obj_add_event_cb(card, [](lv_event_t* e) { delete static_cast<CountryRow*>(lv_event_get_user_data(e)); },
                        LV_EVENT_DELETE, row);
    // A fixed column with room for a long callsign; a longer one still pushes them right.
    static const auto place = [](CountryRow* r) {
        lv_obj_update_layout(r->main);
        const int32_t main_right = lv_obj_get_x(r->main) + lv_obj_get_width(r->main);
        int32_t x = std::max<int32_t>(140, main_right + 8);
        if (!lv_obj_has_flag(r->flag, LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_set_pos(r->flag, x, 8);
            x += 16 + 5;
        }
        lv_obj_set_pos(r->country, x, 5);
        lv_obj_set_width(r->country, std::max<int32_t>(0, 252 - x));   // up to where the time starts
    };
    reactive::observe_obj(flag, vm.call_flag_subject(), [](lv_observer_t* observer, lv_subject_t* subject) {
        auto* r = static_cast<CountryRow*>(lv_observer_get_user_data(observer));
        const char* code = lv_subject_get_string(subject);
        const char* previous = lv_subject_get_previous_string(subject);
        if (previous && std::strcmp(code, previous) == 0 && lv_image_get_src(r->flag)) {
            return;   // the same caller: keep the decoded image
        }
        const auto path = code[0] ? r->assets->resolve(std::string("images/flags/") + code + ".png")
                                  : std::filesystem::path();
        if (path.empty()) {
            lv_obj_add_flag(r->flag, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_image_set_src(r->flag, ("A:" + path.string()).c_str());
            lv_obj_remove_flag(r->flag, LV_OBJ_FLAG_HIDDEN);
        }
        place(r);
    }, row);
    reactive::observe_obj(main, vm.call_main_subject(), [](lv_observer_t* observer, lv_subject_t*) {
        place(static_cast<CountryRow*>(lv_observer_get_user_data(observer)));
    }, row);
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
        // The caller's flag, between the callsign and the rest.
        auto* flag = lv_image_create(content);
        lv_obj_set_pos(flag, 94, y + 2);
        lv_obj_add_flag(flag, LV_OBJ_FLAG_HIDDEN);
        reactive::observe_obj(flag, vm.heard_flag_subject(row), [](lv_observer_t* observer, lv_subject_t* subject) {
            auto* image = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
            auto* assets = static_cast<app::AssetManager*>(lv_observer_get_user_data(observer));
            const char* code = lv_subject_get_string(subject);
            const char* previous = lv_subject_get_previous_string(subject);
            if (previous && std::strcmp(code, previous) == 0 && lv_image_get_src(image)) {
                return;   // the same flag: keep the decoded image
            }
            const auto path = code[0] ? assets->resolve(std::string("images/flags/") + code + ".png")
                                      : std::filesystem::path();
            if (path.empty()) {
                lv_obj_add_flag(image, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_image_set_src(image, ("A:" + path.string()).c_str());
                lv_obj_remove_flag(image, LV_OBJ_FLAG_HIDDEN);
            }
        }, &assets());
        auto* info = ui_label(content, dark, small, 114, y, 148);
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
