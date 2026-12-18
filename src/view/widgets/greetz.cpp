/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "greetz.h"

#include <cctype>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

namespace view::widgets {
namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 170;
constexpr int kScale = 3;              // 8x8 font drawn as 24x24
constexpr int kCell = 8 * kScale;
constexpr int kSpeed = 3;              // scroll pixels per frame
constexpr uint32_t kFrameMs = 30;

const char kMessage[] = "GREETZ TO THE HAMSEXY CREW FROM MRJOSHUA XXX B=====================D";

// "Music=Off" (any case, spaces allowed): a setting in greetz.txt rather than part of the message.
bool is_music_setting(const std::string& line, bool& music) {
    std::string squashed;
    for (char c : line) {
        if (c != ' ' && c != '\t') squashed += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (squashed.rfind("music=", 0) != 0) return false;
    const std::string value = squashed.substr(6);
    music = !(value == "off" || value == "no" || value == "0" || value == "false");
    return true;
}

// The scroller text: ~/.config/cardspot/greetz.txt if it has any, else the built-in message. Lines are joined
// with spaces and anything the 8x8 font can't draw becomes a space. A "Music=Off" line turns the chiptune off.
std::string load_message(bool& music) {
    music = true;
    std::string text;
    if (const char* home = std::getenv("HOME")) {
        std::ifstream file(std::string(home) + "/.config/cardspot/greetz.txt");
        std::string line;
        while (std::getline(file, line) && text.size() < 4000) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty() || is_music_setting(line, music)) continue;
            if (!text.empty()) text += ' ';
            text += line;
        }
    }
    for (char& c : text) {
        if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E) c = ' ';
    }
    if (text.find_first_not_of(' ') == std::string::npos) text = kMessage;
    return text + std::string(12, ' ');
}
const char kTitle[] = "*** CARDSPOT ***";

uint32_t rgb(int r, int g, int b) {
    return 0xFF000000U | (static_cast<uint32_t>(std::clamp(r, 0, 255)) << 16) |
           (static_cast<uint32_t>(std::clamp(g, 0, 255)) << 8) | static_cast<uint32_t>(std::clamp(b, 0, 255));
}

// Hue 0..359 at full saturation, scaled by brightness 0..256.
uint32_t hue(int degrees, int brightness = 256) {
    degrees = ((degrees % 360) + 360) % 360;
    const int sector = degrees / 60;
    const int f = (degrees % 60) * 255 / 60;
    int r = 0, g = 0, b = 0;
    switch (sector) {
        case 0: r = 255; g = f; break;
        case 1: r = 255 - f; g = 255; break;
        case 2: g = 255; b = f; break;
        case 3: g = 255 - f; b = 255; break;
        case 4: r = f; b = 255; break;
        default: r = 255; b = 255 - f; break;
    }
    return rgb(r * brightness / 256, g * brightness / 256, b * brightness / 256);
}

} // namespace

Greetz::~Greetz() {
    if (timer_) lv_timer_delete(timer_);
}

void Greetz::build() {
    if (core_obj_ || !parent_) return;

    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(core_obj_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(core_obj_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);

    pixels_.assign(static_cast<size_t>(kWidth) * kHeight, 0xFF000000U);
    canvas_ = lv_canvas_create(core_obj_);
    lv_canvas_set_buffer(canvas_, pixels_.data(), kWidth, kHeight, LV_COLOR_FORMAT_XRGB8888);
    lv_obj_center(canvas_);

    for (int i = 0; i < 70; ++i) {
        seed_ = seed_ * 1103515245U + 12345U;
        stars_.push_back({static_cast<int>((seed_ >> 8) % kWidth), static_cast<int>((seed_ >> 20) % kHeight), 1 + i % 3});
    }

    timer_ = lv_timer_create(tick_cb, kFrameMs, this);
    lv_timer_pause(timer_);
    lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void Greetz::show() {
    if (!core_obj_) build();
    message_ = load_message(music_on_);
    frame_ = 0;
    scroll_ = -kWidth;   // the message enters from the right
    lv_obj_move_foreground(core_obj_);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    draw_frame();
    lv_timer_resume(timer_);
    if (music_on_) music_.play();
}

void Greetz::change_volume(int direction) {
    music_.set_volume(music_.volume() + direction);
    if (!music_on_ && direction > 0) toggle_music();   // turning it up unmutes
}

void Greetz::toggle_music() {
    music_on_ = !music_on_;
    if (music_on_) music_.play();
    else music_.stop();
}

void Greetz::hide() {
    if (!core_obj_) return;
    lv_timer_pause(timer_);
    lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    music_.stop();
}

bool Greetz::visible() const {
    return core_obj_ && !lv_obj_has_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void Greetz::tick_cb(lv_timer_t* timer) {
    auto* self = static_cast<Greetz*>(lv_timer_get_user_data(timer));
    if (self && self->visible()) self->draw_frame();
}

void Greetz::put(int x, int y, uint32_t colour) {
    if (x >= 0 && x < kWidth && y >= 0 && y < kHeight) pixels_[static_cast<size_t>(y) * kWidth + x] = colour;
}

void Greetz::block(int x, int y, int size, uint32_t colour) {
    for (int dy = 0; dy < size; ++dy) {
        for (int dx = 0; dx < size; ++dx) put(x + dx, y + dy, colour);
    }
}

// Draws one glyph of LVGL's unscii 8x8 font, each pixel a scale x scale block. Every glyph column rides the
// sine wave at its own screen x, which is what bends the text. Rows are coloured like copper bars.
void Greetz::draw_char(uint32_t letter, int x, int scale, int base_y, uint32_t frame, bool shadow) {
    const lv_font_t* font = &lv_font_unscii_8;
    lv_font_glyph_dsc_t dsc{};
    if (!lv_font_get_glyph_dsc(font, &dsc, letter, 0)) return;
    const auto* fdsc = static_cast<const lv_font_fmt_txt_dsc_t*>(font->dsc);
    const auto& glyph = fdsc->glyph_dsc[dsc.gid.index];
    const uint8_t* bitmap = fdsc->glyph_bitmap + glyph.bitmap_index;
    const int top = font->line_height - font->base_line - glyph.box_h - glyph.ofs_y;

    for (int col = 0; col < glyph.box_w; ++col) {
        const int sx = x + (glyph.ofs_x + col) * scale;
        if (sx + scale < 0 || sx >= kWidth) continue;
        const int wave = scale == 1 ? 0
                                    : static_cast<int>(28.0 * std::sin(sx * 0.022 + frame * 0.09));
        for (int row = 0; row < glyph.box_h; ++row) {
            const int bit = row * glyph.box_w + col;   // 1 bpp, rows packed back to back
            if (!(bitmap[bit >> 3] & (0x80 >> (bit & 7)))) continue;
            const int sy = base_y + wave + (top + row) * scale;
            if (shadow) {
                block(sx + scale, sy + scale, scale, rgb(20, 0, 60));
            } else {
                block(sx, sy, scale, hue(static_cast<int>(row * 28 + frame * 6)));
            }
        }
    }
}

void Greetz::draw_scroller() {
    const int length = static_cast<int>(message_.size());
    const int first = scroll_ >= 0 ? scroll_ / kCell : -((-scroll_ + kCell - 1) / kCell);
    const int base_y = 70;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = first; i * kCell - scroll_ < kWidth; ++i) {
            const int x = i * kCell - scroll_;
            if (i < 0) continue;
            const char letter = message_[static_cast<size_t>(i % length)];
            if (letter == ' ') continue;
            draw_char(static_cast<unsigned char>(letter), x, kScale, base_y, frame_, pass == 0);
        }
    }
    scroll_ += kSpeed;
    if (scroll_ >= length * kCell) scroll_ -= length * kCell;   // round again, seamlessly
}

void Greetz::draw_title() {
    const int length = static_cast<int>(std::strlen(kTitle));
    int x = (kWidth - length * 8) / 2;
    for (int i = 0; i < length; ++i, x += 8) {
        // A colour wave along the title.
        const lv_font_t* font = &lv_font_unscii_8;
        lv_font_glyph_dsc_t dsc{};
        if (!lv_font_get_glyph_dsc(font, &dsc, static_cast<unsigned char>(kTitle[i]), 0)) continue;
        const auto* fdsc = static_cast<const lv_font_fmt_txt_dsc_t*>(font->dsc);
        const auto& glyph = fdsc->glyph_dsc[dsc.gid.index];
        const uint8_t* bitmap = fdsc->glyph_bitmap + glyph.bitmap_index;
        const int top = font->line_height - font->base_line - glyph.box_h - glyph.ofs_y;
        const uint32_t colour = hue(static_cast<int>(i * 22 - frame_ * 8), 230);
        for (int row = 0; row < glyph.box_h; ++row) {
            for (int col = 0; col < glyph.box_w; ++col) {
                const int bit = row * glyph.box_w + col;
                if (bitmap[bit >> 3] & (0x80 >> (bit & 7))) put(x + glyph.ofs_x + col, 6 + top + row, colour);
            }
        }
    }
}

void Greetz::draw_frame() {
    std::fill(pixels_.begin(), pixels_.end(), 0xFF000000U);

    // Starfield: three layers at different speeds and brightness.
    for (auto& star : stars_) {
        star.x -= star.speed;
        if (star.x < 0) {
            seed_ = seed_ * 1103515245U + 12345U;
            star.x = kWidth - 1;
            star.y = static_cast<int>((seed_ >> 16) % kHeight);
        }
        const int level = 70 + star.speed * 60;
        put(star.x, star.y, rgb(level, level, level));
        if (star.speed == 3) put(star.x + 1, star.y, rgb(120, 120, 160));
    }

    // Copper bars: four glowing bars bobbing on sine waves, behind the text.
    for (int bar = 0; bar < 4; ++bar) {
        const int centre = 95 + static_cast<int>(50.0 * std::sin(frame_ * 0.045 + bar * 0.9));
        const int bar_hue = bar * 90 + static_cast<int>(frame_);
        for (int dy = -6; dy <= 6; ++dy) {
            const int y = centre + dy;
            if (y < 18 || y >= kHeight) continue;
            const uint32_t colour = hue(bar_hue, 256 - std::abs(dy) * 38);
            std::fill_n(pixels_.begin() + static_cast<long>(y) * kWidth, kWidth, colour);
        }
    }

    // A thin rainbow rule under the title, like a raster line.
    for (int x = 0; x < kWidth; ++x) put(x, 17, hue(x * 2 + static_cast<int>(frame_ * 4), 200));

    draw_title();
    draw_scroller();

    ++frame_;
    lv_obj_invalidate(canvas_);
}

} // namespace view::widgets
