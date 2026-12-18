/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <atomic>
#include <thread>

namespace audio {

// A short original four-channel tune in the style of old Amiga demos and trainers (drums, octave bass, 50 Hz
// chord arpeggios and a square-wave lead with echo), synthesised on the fly and played through aplay.
// It loops until stop(). Silent if aplay is missing or there is no sound device.
class Chiptune {
public:
    Chiptune() = default;
    ~Chiptune();
    Chiptune(const Chiptune&) = delete;
    Chiptune& operator=(const Chiptune&) = delete;

    void play();
    void stop();

    // Loudness in steps of 0 (silent) to kMaxVolume, applied as it plays. Kept between plays.
    static constexpr int kMaxVolume = 10;
    int volume() const { return volume_; }
    void set_volume(int volume);

private:
    void run();

    std::thread thread_;
    std::atomic<int> volume_{kMaxVolume};
    std::atomic<bool> stop_{false};
    std::atomic<int> child_{-1};
};

} // namespace audio
