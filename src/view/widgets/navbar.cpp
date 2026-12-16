/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "navbar.h"

#include "asset_manager.h"
#include "bindings.h"
#include "linux_input.h"
#include "theme.h"
#include "ui_const.h"
#include "hotspot/hotspot_engine.h"

namespace view::widgets {

namespace {

struct IconSpec {
    const char* text;
    lv_event_cb_t click_cb;
};

constexpr std::array<int32_t, 5> kNavButtonXOffsets = {20, 12, 2, -10, -20};

viewmodel::BaseViewModel* view_model_of(lv_event_t* event) {
    return static_cast<viewmodel::BaseViewModel*>(lv_event_get_user_data(event));
}

} // namespace

NavBar::NavBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

NavBar::~NavBar() {
    for (size_t i = 0; i < icon_buttons_.size(); ++i) {
        if (icon_buttons_[i]) {
            platform::unregister_nav_button(i, icon_buttons_[i]->root());
        }
    }
    for (auto** observer : {&page_observer_, &theme_observer_, &running_observer_}) {
        if (*observer) {
            lv_observer_remove(*observer);
            *observer = nullptr;
        }
    }
}

void NavBar::build() {
    if (core_obj_) {
        return;
    }

    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), kNavBarHeight);
    lv_obj_align(core_obj_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(core_obj_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(core_obj_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(core_obj_, 8, 0);
    lv_obj_set_style_pad_right(core_obj_, 8, 0);
    reactive::bind_theme(core_obj_, view_model_.dark_mode_subject(), reactive::ThemeRole::Bar);

    create_icon_buttons();

    page_observer_ = reactive::observe_obj(core_obj_, view_model_.current_page_subject(), update_icons_cb, this);
    theme_observer_ = reactive::observe_obj(core_obj_, view_model_.dark_mode_subject(), update_icons_cb, this);
    running_observer_ = reactive::observe_obj(core_obj_, view_model_.running_subject(), update_icons_cb, this);
    update_icon_buttons();
}

void NavBar::create_icon_buttons() {
    const auto light_color = view::palette(false).text;
    const auto dark_color = view::palette(true).text;
    icon_font_ = assets_.load_standard_font(10, app::StandardFontWeight::Regular);

    for (size_t i = 0; i < icon_buttons_.size(); ++i) {
        icon_buttons_[i] = std::make_unique<IconButton>(core_obj_,
                                                        view_model_,
                                                        52,
                                                        24,
                                                        "",
                                                        icon_font_ ? icon_font_ : &lv_font_montserrat_14,
                                                        light_color,
                                                        dark_color,
                                                        nullptr,
                                                        &view_model_,
                                                        true);
        icon_buttons_[i]->build();
        lv_obj_set_style_translate_x(icon_buttons_[i]->root(), kNavButtonXOffsets[i], 0);
        platform::register_nav_button(i, icon_buttons_[i]->root());
    }
}

void NavBar::update_icon_buttons() {
    const bool settings_page = view_model_.current_page() == model::AppPage::Settings;
    if (settings_page) lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    platform::set_nav_shortcut_mode(false);

    const bool running = lv_subject_get_int(view_model_.running_subject()) != 0;
    const std::array<IconSpec, 5> icons = {{
        {"Status", status_cb},
        {"Log", log_cb},
        {"Info", info_cb},
        {running ? "Stop" : "Start", toggle_cb},
        {"Setup", settings_cb},
    }};

    for (size_t i = 0; i < icon_buttons_.size(); ++i) {
        auto& button = icon_buttons_[i];
        if (!button || !button->root()) {
            continue;
        }
        button->set_text(icons[i].text);
        lv_obj_remove_event_cb(button->root(), status_cb);
        lv_obj_remove_event_cb(button->root(), log_cb);
        lv_obj_remove_event_cb(button->root(), info_cb);
        lv_obj_remove_event_cb(button->root(), toggle_cb);
        lv_obj_remove_event_cb(button->root(), settings_cb);
        // On settings the bar is hidden: the Settings page handles its own keys.
        if (icons[i].click_cb && !settings_page) {
            lv_obj_add_event_cb(button->root(), icons[i].click_cb, LV_EVENT_CLICKED, &view_model_);
            button->set_enabled(true);
        } else {
            button->set_enabled(false);
        }
    }
}

void NavBar::status_cb(lv_event_t* event) {
    if (auto* vm = view_model_of(event)) vm->show_page(model::AppPage::Status);
}

void NavBar::log_cb(lv_event_t* event) {
    if (auto* vm = view_model_of(event)) vm->show_page(model::AppPage::Log);
}

void NavBar::info_cb(lv_event_t* event) {
    if (auto* vm = view_model_of(event)) vm->show_page(model::AppPage::Info);
}

void NavBar::toggle_cb(lv_event_t* event) {
    if (auto* vm = view_model_of(event)) vm->request_toggle();
}

void NavBar::settings_cb(lv_event_t* event) {
    if (auto* vm = view_model_of(event)) vm->open_settings(hotspot::Engine::find_modems());
}

void NavBar::update_icons_cb(lv_observer_t* observer, lv_subject_t* subject) {
    LV_UNUSED(subject);
    auto* nav_bar = static_cast<NavBar*>(lv_observer_get_user_data(observer));
    if (nav_bar) {
        nav_bar->update_icon_buttons();
    }
}

} // namespace view::widgets
