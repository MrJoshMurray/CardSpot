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
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class IModemPort;   // MMDVMHost's ModemPort.h

namespace hotspot {
class Engine;
}
// The gateways' in-process MQTT stand-ins call this (third_party/*Gateway/MQTTConnection.cpp).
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
    bool page{false};             // a POCSAG page sent from DAPNET: dst_id is the RIC
    std::string text;             // the page's message
    bool network{false};          // false: heard on RF (your radio)
    uint32_t src_id{0};
    std::string src;              // callsign from the ID file, or the ID
    std::string name;             // the caller's first name from the ID file, or ""
    bool group{true};
    uint32_t dst_id{0};
    float duration_s{0.0f};
    float ber{0.0f};
    float loss{0.0f};
    std::chrono::steady_clock::time_point started{};
    std::chrono::system_clock::time_point ended{};
};

// A "kerchunk": a network transmission shorter than this (someone keying up to test a repeater or hotspot). It
// is left out of the last-heard list, and a network call only shows (and wakes the screen) once it is this long.
constexpr float kKerchunkSeconds = 2.0f;

// Whether a call in progress is long enough to show: calls from your radio and pages show at once.
inline bool call_shown(const Call& call, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) {
    return !call.network || call.page || now - call.started >= std::chrono::duration<float>(kKerchunkSeconds);
}

struct ModemPort {
    std::string path;    // what MMDVMHost opens
    std::string label;   // a short name for the Settings page
};

// Modem ports the app supplies itself, such as the desktop app's Bluetooth LE link. A modem setting that begins with
// "<scheme>:" (say "ble:") goes to the factory registered for that scheme, which gets the rest of the setting and
// returns a new IModemPort (MMDVMHost's ModemPort.h) for MMDVMHost to own. Register before starting the hotspot.
using ModemPortMaker = std::function<IModemPort*(const std::string& rest)>;
void register_modem_port(const std::string& scheme, ModemPortMaker maker);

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
    bool dapnet_running{false};             // DAPNETGateway is up
    std::string dapnet_link;                // "Logged in", "Connecting", "Login refused", ...
    unsigned int pages_sent{0};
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
        std::string dapnet_ini;    // DAPNETGateway.ini
        std::string id_file;       // DMRIds.dat, to show callsigns
        std::string log_file;      // hotspot.log: every log line is appended (empty = none); kept under 1 MB
        P25Files p25;
    };

    // Starts (or restarts) the hotspot with these settings. Returns at once: the old run is stopped and the new
    // one started on the engine's control thread, so a program that is slow to stop (a gateway stuck connecting to
    // an unreachable server, say) never freezes the screen.
    void start(const Settings& settings, const Paths& paths);
    // Stops the hotspot. Returns at once; the control thread waits for MMDVMHost and the gateways to close.
    void stop();
    bool started() const { return started_; }

    // Settings the running host picks up without a restart (Normalise gain). start() applies them too.
    static void apply_live_settings(const Settings& settings);

    // On the UI thread: applies what the host thread reported since the last call.
    void poll();
    const Status& status() const { return status_; }

    // Shows invented activity instead of running MMDVMHost, for the desktop simulator and screenshots.
    void set_demo(bool demo) { demo_ = demo; }

    static std::vector<ModemPort> find_modems();
    static std::string choose_modem(const std::string& setting);

    static constexpr size_t kMaxHeard = 20;
    static constexpr size_t kMaxLog = 200;
    void append_log_file(const std::string& line);
    std::string log_file_;

private:
    struct Message {
        std::string topic;
        std::string text;
    };

    void run_thread(Settings settings, Paths paths);

    // The control thread: does the waiting that stopping and starting take. Only it touches the threads below;
    // only the UI thread touches status_.
    struct Command {
        enum Kind { Stop, Refresh, Run } kind{Stop};
        Settings settings;
        Paths paths;
        bool keep_dapnet{false};   // POCSAG is unchanged: leave DAPNET logged in (M only swaps DMR and P25)
        uint64_t generation{0};
    };
    void request(Command command);   // UI thread
    void control_loop();
    void signal_stop(bool keep_dapnet);   // asks what is running to stop, without waiting
    void join_all();                      // control thread: waits for all but DAPNET to close
    void stop_dapnet();                   // control thread: and DAPNET
    void launch(const Command& command);
    std::mutex control_mutex_;
    std::condition_variable control_cv_;
    std::vector<Command> commands_;   // at most one: the latest
    bool quit_{false};
    std::atomic<uint64_t> generation_{0};
    std::atomic<bool> accept_{true};  // false while a run is being replaced: its last messages are dropped
    std::atomic<bool> keep_dapnet_{false};   // ...except DAPNET's, when it stays logged in
    std::string ui_dapnet_key_;       // UI thread: what the DAPNET gateway was last asked to run with
    // DAPNETGateway runs on its own thread with its own stop flag, so a restart can leave it logged in: DAPNET's
    // server stops answering an address that logs in too often.
    std::thread dapnet_thread_;
    std::atomic<bool> dapnet_stop_{false};
    std::string dapnet_key_;          // control thread: what the running gateway runs with
    struct Gateway {
        const char* name;                        // "P25", "DAPNET"
        int (*main)(int argc, char** argv);      // the gateway's renamed main()
        void (*reset_stop)();
        std::string ini;
        std::function<bool(std::string&)> write_ini;
    };
    void run_gateway(Gateway gateway, std::atomic<bool>& stop);
    void apply_gateway_log(const std::string& gateway, const std::string& line);
    void apply_gateway_json(const std::string& gateway, const std::string& text);
    void add_page(uint32_t ric, const std::string& text);
    friend void ::CardSpotGatewayEvent(const char* gateway, const char* topic, const char* text);
    void post(const char* topic, const std::string& text);
    void apply(const Message& message);
    void apply_log(const std::string& line);
    void apply_json(const std::string& text);
    void apply_app(const std::string& text);
    void finish_call(int slot, float duration, float ber, float loss);
    void demo_tick();
    bool wait_or_stop(int milliseconds, const std::atomic<bool>& stop);

    static void event_sink(const char* topic, const char* text, void* context);

    Status status_;
    std::thread thread_;
    std::vector<std::thread> gateway_threads_;
    // Fetches the P25 reflector list while the hotspot cannot start yet (say, no DMR ID), so it is ready.
    std::thread refresh_thread_;
    std::atomic<bool> refresh_stop_{false};
    std::atomic<bool> stop_{false};
    bool started_{false};
    bool demo_{false};
    std::chrono::steady_clock::time_point demo_start_{};
    int demo_step_{0};

    std::mutex mutex_;
    std::vector<Message> pending_;

    // Declared last, so everything it uses exists before it starts.
    std::thread control_;
};

} // namespace hotspot
