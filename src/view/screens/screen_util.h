/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "asset_manager.h"
#include "bindings.h"
#include "theme.h"

#include "lvgl.h"

namespace screen {

// The device's Noto font, or the closest built-in Montserrat on the desktop simulator.
inline const lv_font_t* ui_font(app::AssetManager& assets, uint16_t size, bool bold = false) {
    auto* font = assets.load_standard_font(size, bold ? app::StandardFontWeight::Bold : app::StandardFontWeight::Regular);
    if (font) return font;
    if (size <= 10) return &lv_font_montserrat_10;
    if (size <= 12) return &lv_font_montserrat_12;
    if (size <= 14) return &lv_font_montserrat_14;
    if (size <= 16) return &lv_font_montserrat_16;
    if (size <= 18) return &lv_font_montserrat_18;
    if (size <= 20) return &lv_font_montserrat_20;
    if (size <= 24) return &lv_font_montserrat_24;
    return &lv_font_montserrat_28;
}

// A themed label at a fixed place. Bind its text afterwards, or pass static text.
inline lv_obj_t* ui_label(lv_obj_t* parent, lv_subject_t* dark_mode, const lv_font_t* font, int32_t x, int32_t y,
                          int32_t width, const char* text = "") {
    auto* label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_size(label, width, lv_font_get_line_height(font));   // one line; long text ends in "..."
    lv_obj_set_pos(label, x, y);
    lv_obj_set_style_text_font(label, font, 0);
    reactive::bind_theme(label, dark_mode, reactive::ThemeRole::Text);
    return label;
}

// Secondary text: a grey that follows the theme (registered after the label's own theme binding, so it wins).
inline void ui_dim(lv_obj_t* label, lv_subject_t* dark_mode) {
    reactive::observe_obj(label, dark_mode, [](lv_observer_t* observer, lv_subject_t* subject) {
        auto* obj = static_cast<lv_obj_t*>(lv_observer_get_target(observer));
        const bool dark = lv_subject_get_int(subject) != 0;
        lv_obj_set_style_text_color(obj, dark ? lv_color_hex(0x9a9a9a) : lv_color_hex(0x707070), 0);
    });
}

} // namespace screen
