/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "audio/chiptune.h"
#include "base_widget.h"

#include <cstdint>
#include <string>
#include <vector>

namespace view::widgets {

// The F12 easter egg: an old-school demo screen. A starfield, copper bars and a sine-wave scroller in a chunky
// 8x8 font, drawn into a full-screen canvas, with a chiptune, until ESC.
class Greetz : public BaseWidgets {
public:
    explicit Greetz(lv_obj_t* parent) : BaseWidgets(parent) {}
    ~Greetz() override;

    void build() override;
    void show();
    void hide();
    bool visible() const;
    // The keyboard's mute and volume keys while it shows. Mute lasts until it is shown again; the volume stays.
    void toggle_music();
    void change_volume(int direction);

private:
    struct Star {
        int x;
        int y;
        int speed;
    };

    static void tick_cb(lv_timer_t* timer);
    void draw_frame();
    void put(int x, int y, uint32_t rgb);
    void block(int x, int y, int size, uint32_t rgb);
    void draw_char(uint32_t letter, int x, int scale, int base_y, uint32_t frame, bool shadow);
    void draw_scroller();
    void draw_title();

    lv_obj_t* canvas_{nullptr};
    lv_timer_t* timer_{nullptr};
    std::vector<uint32_t> pixels_;
    std::vector<Star> stars_;
    uint32_t frame_{0};
    uint32_t seed_{12345};
    int scroll_{0};
    std::string message_;
    audio::Chiptune music_;
    bool music_on_{true};
};

} // namespace view::widgets
