/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "hotspot_settings.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hotspot {
class Engine;
}
// P25Gateway's in-process MQTT stand-in calls this (third_party/P25Gateway/MQTTConnection.cpp).
void CardSpotGatewayEvent(const char* gateway, const char* topic, const char* text);

namespace hotspot {

enum class EngineState {
    Stopped,      // not started, or stopped by the user
    NeedsSetup,   // the settings are incomplete
    Starting,     // MMDVMHost is opening the modem and the network
    Running,      // the modem answered and the host is running
    Retrying,     // no modem, or the host stopped: trying again shortly
};

enum class ModemState { Unknown, NotFound, Opening, Ready, Error };
enum class NetState { Off, Connecting, Connected, LoginFailed, Error };

struct Call {
    int slot{0};                  // 1 or 2 for DMR; 0 for P25
    bool p25{false};
    bool network{false};          // false: heard on RF (your radio)
    uint32_t src_id{0};
    std::string src;              // callsign from the ID file, or the ID
    bool group{true};
    uint32_t dst_id{0};
    float duration_s{0.0f};
    float ber{0.0f};
    float loss{0.0f};
    std::chrono::steady_clock::time_point started{};
    std::chrono::system_clock::time_point ended{};
};

struct ModemPort {
    std::string path;    // what MMDVMHost opens
    std::string label;   // a short name for the Settings page
};

struct Status {
    EngineState engine{EngineState::Stopped};
    ModemState modem{ModemState::Unknown};
    NetState net{NetState::Off};
    std::string modem_port;
    std::string modem_description;
    std::string problem;                    // the latest reason the hotspot is not working
    std::string mode{"idle"};               // MMDVMHost's mode: idle, DMR, P25, error, lockout
    std::array<bool, 3> active{};           // DMR slots 1 and 2; index 0 is P25
    std::array<Call, 3> calls{};            // the call in progress on each
    bool p25_running{false};                // P25Gateway is up
    std::string p25_link;                   // "TG 10200", "Not linked", "TG 10200 not found"
    int p25_reflectors{-1};                 // how many the gateway loaded; -1 = not yet known
    std::deque<Call> heard;                 // newest first
    std::deque<std::string> log;            // newest last
    uint64_t revision{0};                   // changes whenever anything above does
};

// Runs G4KLX's MMDVMHost on a thread inside the app, for DMR only, logged straight in to a DMR master.
class Engine {
public:
    Engine();
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    struct Paths {
        std::string ini;           // MMDVM-Host.ini, written on each start
        std::string gateway_ini;   // P25Gateway.ini
        std::string id_file;       // DMRIds.dat, to show callsigns
        P25Files p25;
    };

    // Starts (or restarts) the hotspot with these settings.
    void start(const Settings& settings, const Paths& paths);
    // Stops the hotspot and waits for MMDVMHost to close the modem and the network.
    void stop();
    bool started() const { return started_; }

    // On the UI thread: applies what the host thread reported since the last call.
    void poll();
    const Status& status() const { return status_; }

    // Shows invented activity instead of running MMDVMHost, for the desktop simulator and screenshots.
    void set_demo(bool demo) { demo_ = demo; }

    static std::vector<ModemPort> find_modems();
    static std::string choose_modem(const std::string& setting);

    static constexpr size_t kMaxHeard = 20;
    static constexpr size_t kMaxLog = 200;

private:
    struct Message {
        std::string topic;
        std::string text;
    };

    void run_thread(Settings settings, Paths paths);
    void run_gateway(Settings settings, Paths paths);
    void apply_gateway_log(const std::string& line);
    void apply_gateway_json(const std::string& text);
    friend void ::CardSpotGatewayEvent(const char* gateway, const char* topic, const char* text);
    void post(const char* topic, const std::string& text);
    void apply(const Message& message);
    void apply_log(const std::string& line);
    void apply_json(const std::string& text);
    void apply_app(const std::string& text);
    void finish_call(int slot, float duration, float ber, float loss);
    void demo_tick();
    bool wait_or_stop(int milliseconds);

    static void event_sink(const char* topic, const char* text, void* context);

    Status status_;
    std::thread thread_;
    std::thread gateway_thread_;
    std::atomic<bool> stop_{false};
    bool started_{false};
    bool demo_{false};
    std::chrono::steady_clock::time_point demo_start_{};
    int demo_step_{0};

    std::mutex mutex_;
    std::vector<Message> pending_;
};

} // namespace hotspot
