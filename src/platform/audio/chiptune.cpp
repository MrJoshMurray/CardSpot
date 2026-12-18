/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "chiptune.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#ifndef _WIN32
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace audio {
namespace {

constexpr int kRate = 22050;
constexpr int kStep = kRate * 60 / 125 / 4;   // a sixteenth note at 125 BPM
constexpr int kBars = 8;
constexpr int kSteps = kBars * 16;
constexpr float kPi = 3.14159265f;

// Eight bars: Am F C G Am F G E.
constexpr std::array<std::array<int, 3>, kBars> kChords{{
    {57, 60, 64}, {57, 60, 65}, {55, 60, 64}, {55, 59, 62},
    {57, 60, 64}, {57, 60, 65}, {55, 59, 62}, {56, 59, 64},
}};
constexpr std::array<int, kBars> kBass{45, 41, 48, 43, 45, 41, 43, 40};

struct Note {
    int bar;
    int step;
    int midi;
    int length;   // in steps
};

// The lead tune (original).
constexpr Note kLead[] = {
    {0, 0, 69, 2}, {0, 2, 72, 2}, {0, 4, 76, 4}, {0, 8, 74, 2}, {0, 10, 72, 2}, {0, 12, 69, 4},
    {1, 0, 69, 2}, {1, 2, 72, 2}, {1, 4, 77, 4}, {1, 8, 76, 2}, {1, 10, 72, 2}, {1, 12, 69, 2}, {1, 14, 67, 2},
    {2, 0, 67, 2}, {2, 2, 72, 2}, {2, 4, 76, 6}, {2, 10, 79, 2}, {2, 12, 76, 4},
    {3, 0, 74, 4}, {3, 4, 71, 2}, {3, 6, 74, 2}, {3, 8, 79, 6},
    {4, 0, 76, 2}, {4, 2, 76, 2}, {4, 4, 81, 4}, {4, 8, 79, 2}, {4, 10, 76, 2}, {4, 12, 72, 4},
    {5, 0, 77, 4}, {5, 4, 81, 2}, {5, 6, 79, 2}, {5, 8, 77, 2}, {5, 10, 76, 2}, {5, 12, 72, 4},
    {6, 0, 74, 2}, {6, 2, 79, 2}, {6, 4, 83, 4}, {6, 8, 81, 2}, {6, 10, 79, 2}, {6, 12, 74, 4},
    {7, 0, 71, 2}, {7, 2, 76, 2}, {7, 4, 80, 4}, {7, 8, 83, 4}, {7, 12, 80, 2}, {7, 14, 76, 2},
};

float hz(int midi) {
    return 440.0f * std::pow(2.0f, (midi - 69) / 12.0f);
}

float square(float phase, float duty) {
    return phase - std::floor(phase) < duty ? 1.0f : -1.0f;
}

class Synth {
public:
    Synth() {
        for (const auto& note : kLead) lead_[note.bar * 16 + note.step] = {note.midi, note.length};
        echo_.assign(static_cast<size_t>(kStep * 3), 0.0f);
    }

    int16_t next() {
        const int step = (sample_ / kStep) % kSteps;
        const int in_step = sample_ % kStep;
        const int bar = step / 16;
        const int beat_step = step % 16;
        const float t_step = static_cast<float>(in_step) / kRate;

        if (in_step == 0) start_step(step);

        float out = 0.0f;

        // Drums: kick on 1 and 3 (and a push on the "and" of 3), snare on 2 and 4, closed hats on eighths.
        const bool kick = beat_step == 0 || beat_step == 8 || beat_step == 10;
        const bool snare = beat_step == 4 || beat_step == 12;
        const bool hat = beat_step % 2 == 0;
        if (kick) {
            kick_phase_ += (45.0f + 110.0f * std::exp(-t_step * 30.0f)) / kRate;
            out += 0.55f * std::sin(2 * kPi * kick_phase_) * std::exp(-t_step * 9.0f);
        }
        if (snare) {
            out += 0.28f * noise() * std::exp(-t_step * 18.0f);
            out += 0.12f * std::sin(2 * kPi * 190.0f * t_step) * std::exp(-t_step * 25.0f);
        } else if (hat) {
            out += 0.07f * noise() * std::exp(-t_step * 90.0f);
        }

        // Bass: root and octave bouncing on eighths, a fat pulse.
        {
            const int midi = kBass[static_cast<size_t>(bar)] + ((beat_step / 2) % 2 ? 12 : 0);
            bass_phase_ += hz(midi) / kRate;
            const float env = 0.35f + 0.65f * std::exp(-t_step * 8.0f);
            out += 0.17f * square(bass_phase_, 0.35f) * env;
        }

        // Chords as a fast arpeggio, a step every 1/50 s like a tracker's 0xy effect, an octave up.
        {
            const auto& chord = kChords[static_cast<size_t>(bar)];
            const int tick = sample_ / (kRate / 50);
            const int midi = chord[static_cast<size_t>(tick % 3)] + 12;
            arp_phase_ += hz(midi) / kRate;
            const float t_beat = static_cast<float>(sample_ % (kStep * 4)) / kRate;
            out += 0.075f * square(arp_phase_, 0.25f) * (0.4f + 0.6f * std::exp(-t_beat * 4.0f));
        }

        // Lead: square wave with a little delayed vibrato, then an echo three steps behind.
        float lead = 0.0f;
        if (lead_left_ > 0) {
            const float held = static_cast<float>(sample_ - lead_start_) / kRate;
            const float vibrato = held > 0.18f ? 1.0f + 0.006f * std::sin(2 * kPi * 6.0f * held) : 1.0f;
            lead_phase_ += hz(lead_midi_) * vibrato / kRate;
            const float env = std::min(1.0f, held * 200.0f) * (0.55f + 0.45f * std::exp(-held * 5.0f));
            lead = 0.19f * square(lead_phase_, 0.5f) * env;
        }
        const size_t at = static_cast<size_t>(sample_) % echo_.size();
        const float delayed = echo_[at];
        echo_[at] = lead + delayed * 0.35f;
        out += lead + 0.4f * delayed;

        // A gentle low-pass, like the Amiga's output filter, then clip.
        filtered_ += 0.45f * (out - filtered_);
        ++sample_;
        return static_cast<int16_t>(std::clamp(filtered_, -1.0f, 1.0f) * 26000.0f);
    }

private:
    struct LeadNote {
        int midi = 0;
        int length = 0;
    };

    void start_step(int step) {
        if (step % 16 == 0 || step % 16 == 8 || step % 16 == 10) kick_phase_ = 0.0f;
        if (lead_left_ > 0) --lead_left_;
        const auto& note = lead_[step];
        if (note.length > 0) {
            lead_midi_ = note.midi;
            lead_left_ = note.length;
            lead_start_ = sample_;
        }
    }

    float noise() {
        seed_ = seed_ * 1664525U + 1013904223U;
        return static_cast<float>(static_cast<int32_t>(seed_)) / 2147483648.0f;
    }

    std::array<LeadNote, kSteps> lead_{};
    std::vector<float> echo_;
    int sample_ = 0;
    int lead_midi_ = 0;
    int lead_left_ = 0;
    int lead_start_ = 0;
    float kick_phase_ = 0, bass_phase_ = 0, arp_phase_ = 0, lead_phase_ = 0, filtered_ = 0;
    uint32_t seed_ = 22222;
};

} // namespace

Chiptune::~Chiptune() {
    stop();
}

void Chiptune::play() {
#ifndef _WIN32
    stop();
    stop_ = false;
    thread_ = std::thread(&Chiptune::run, this);
#endif
}

void Chiptune::stop() {
#ifndef _WIN32
    stop_ = true;
    const int child = child_.exchange(-1);
    if (child > 0) kill(child, SIGTERM);   // unblocks a write to aplay's pipe
    if (thread_.joinable()) thread_.join();
#endif
}

void Chiptune::run() {
#ifndef _WIN32
    // A write to aplay after it has gone must not end the app.
    std::signal(SIGPIPE, SIG_IGN);

    int pipe_fds[2];
    if (pipe(pipe_fds) != 0) return;
    const pid_t pid = fork();
    if (pid < 0) {
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        return;
    }
    if (pid == 0) {
        dup2(pipe_fds[0], STDIN_FILENO);
        const int null = open("/dev/null", O_WRONLY);
        if (null >= 0) {
            dup2(null, STDOUT_FILENO);
            dup2(null, STDERR_FILENO);
        }
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        const char* argv[] = {"aplay", "-q", "-t", "raw", "-f", "S16_LE", "-r", "22050", "-c", "1",
                              "--buffer-time=200000", "-", nullptr};
        execvp("aplay", const_cast<char* const*>(argv));
        _exit(127);
    }
    close(pipe_fds[0]);
    child_ = pid;
    if (stop_) kill(pid, SIGTERM);

    Synth synth;
    std::array<int16_t, 1024> buffer{};
    while (!stop_) {
        const int volume = volume_;
        for (auto& sample : buffer) {
            sample = static_cast<int16_t>(static_cast<int>(synth.next()) * volume * volume / (kMaxVolume * kMaxVolume));
        }
        const auto* data = reinterpret_cast<const char*>(buffer.data());
        size_t left = sizeof(buffer);
        while (left > 0 && !stop_) {
            const ssize_t wrote = write(pipe_fds[1], data, left);
            if (wrote <= 0) {
                stop_ = true;
                break;
            }
            data += wrote;
            left -= static_cast<size_t>(wrote);
        }
    }
    close(pipe_fds[1]);
    kill(pid, SIGTERM);
    waitpid(pid, nullptr, 0);
    child_ = -1;
#endif
}

void Chiptune::set_volume(int volume) {
    volume_ = std::clamp(volume, 0, kMaxVolume);
}

} // namespace audio
