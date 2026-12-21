/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "hotspot_engine.h"
#include "bridge_console.h"
#include "dmr_ids.h"
#include "dvref_hosts.h"

#include "DMRDirectNetwork.h"
#include "DMRVoiceLeveller.h"
#include "Log.h"
#include "MMDVM-Host.h"
#include "ModemPort.h"
#include "MQTTConnection.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>

// In MMDVM-Host.cpp (built with MMDVM_EMBEDDED). VERSION is defined by its Version.h.
extern const char* VERSION;
void MMDVMHostRequestStop();
void MMDVMHostResetStop();

// In third_party/P25Gateway (built with CARDSPOT_EMBEDDED; main() is renamed p25gw_main()).
int p25gw_main(int argc, char** argv);
void P25GatewayRequestStop();
void P25GatewayResetStop();

// In third_party/DAPNETGateway (main() is renamed dapgw_main()).
int dapgw_main(int argc, char** argv);
void DAPNETGatewayRequestStop();
void DAPNETGatewayResetStop();

namespace {

// Modem ports the app makes itself, by setting scheme ("ble" for "ble:...").
std::mutex g_port_mutex;
std::vector<std::pair<std::string, hotspot::ModemPortMaker>> g_port_makers;

// The registered maker for a modem setting such as "ble:AA:BB:...", with the rest of the setting; none for a device path.
std::pair<hotspot::ModemPortMaker, std::string> port_maker_for(const std::string& setting) {
    std::lock_guard<std::mutex> lock(g_port_mutex);
    for (const auto& [scheme, maker] : g_port_makers) {
        if (setting.size() > scheme.size() && setting.compare(0, scheme.size(), scheme) == 0 && setting[scheme.size()] == ':')
            return {maker, setting.substr(scheme.size() + 1)};
    }
    return {};
}

// What the DMR network factory below needs from the settings of the run in progress.
std::mutex g_network_mutex;
hotspot::Settings g_network_settings;

// The engine the gateways report to (one at a time).
std::atomic<hotspot::Engine*> g_gateway_engine{nullptr};

bool contains(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

// What the DAPNET gateway runs with; "" when POCSAG is off. The same key means the gateway can stay logged in.
std::string dapnet_key(const hotspot::Settings& s, const std::string& ini) {
    if (!s.pocsag_enabled) return {};
    return s.callsign + "|" + s.dapnet_auth_key + "|" + s.dapnet_server + "|" + std::to_string(s.dapnet_port) + "|" + ini;
}

// A message from the DAPNET gateway (or about it).
bool from_dapnet(const std::string& topic, const std::string& text) {
    if (topic.rfind("gw:DAPNET:", 0) == 0) return true;
    return topic == "app" && (text == "gw-up:DAPNET" || text == "gw-down:DAPNET" || text.rfind("problem:DAPNET", 0) == 0);
}

} // namespace

// Called by MMDVMHost (MMDVM-Host.cpp, createDMRNetwork) on the host thread: a direct Homebrew login to the master.
CDMRNetwork* MMDVMHostCreateDMRNetwork(const std::string& address, unsigned short port, const std::string& localAddress,
                                       unsigned short localPort, unsigned int id, bool duplex, bool slot1, bool slot2,
                                       bool debug) {
    hotspot::Settings settings;
    {
        std::lock_guard<std::mutex> lock(g_network_mutex);
        settings = g_network_settings;
    }

    LogInfo("    Type: Direct (to the master)");
    auto* network = new CDMRDirectNetwork(address, port, localAddress, localPort, id, settings.password, duplex,
                                          VERSION, slot1, slot2, debug);
    network->setOptions(settings.options);
    network->setConfig(settings.callsign, settings.rx_frequency_hz, settings.tx_frequency_hz, 1U,
                       static_cast<unsigned int>(settings.color_code), 0.0f, 0.0f, 0, "", "Cardputer Zero", "");
    return network;
}

// Called by MMDVMHost (MMDVM-Host.cpp, createModem) on the host thread: the app's own port for this UARTPort, if any.
IModemPort* MMDVMHostCreateModemPort(const std::string& protocol, const std::string& uartPort, unsigned int) {
    if (protocol != "uart") return nullptr;
    auto [maker, rest] = port_maker_for(uartPort);
    return maker ? maker(rest) : nullptr;
}

void CardSpotGatewayEvent(const char* gateway, const char* topic, const char* text) {
    hotspot::Engine* engine = g_gateway_engine;
    if (engine && gateway && topic && text) {
        engine->post((std::string("gw:") + gateway + ":" + topic).c_str(), text);
    }
}

namespace hotspot {

Engine::Engine() : control_(&Engine::control_loop, this) {}

Engine::~Engine() {
    {
        std::lock_guard<std::mutex> lock(control_mutex_);
        quit_ = true;
    }
    stop();
    control_cv_.notify_one();
    if (control_.joinable()) control_.join();
}

void Engine::event_sink(const char* topic, const char* text, void* context) {
    auto* engine = static_cast<Engine*>(context);
    if (engine && topic && text) {
        engine->post(topic, text);
    }
}

void Engine::post(const char* topic, const std::string& text) {
    if (!accept_ && !(keep_dapnet_ && from_dapnet(topic, text))) return;   // from a run that is being replaced
    std::lock_guard<std::mutex> lock(mutex_);
    if (pending_.size() < 2000) {
        pending_.push_back({topic, text});
    }
}

void Engine::apply_live_settings(const Settings& settings) {
    ::DMRVoiceLevellerSetEnabled(settings.normalise_gain);
}

void Engine::start(const Settings& settings, const Paths& paths) {
    apply_live_settings(settings);
    log_file_ = demo_ ? std::string() : paths.log_file;
    const std::string why = validate(settings);
    const std::string key = why.empty() ? dapnet_key(settings, paths.dapnet_ini) : std::string();
    const bool keep_dapnet = !demo_ && !key.empty() && key == ui_dapnet_key_;
    ui_dapnet_key_ = demo_ ? std::string() : key;

    status_.problem.clear();
    status_.active = {};
    status_.p25_running = false;
    status_.p25_link.clear();
    status_.p25_reflectors = -1;
    if (!keep_dapnet) {
        status_.dapnet_running = false;
        status_.dapnet_link.clear();
    }
    status_.modem = ModemState::Unknown;
    status_.net = NetState::Off;
    status_.mode = "idle";

    if (!why.empty()) {
        started_ = false;
        status_.engine = EngineState::NeedsSetup;
        status_.problem = why;
        ++status_.revision;
        if (!demo_) {
            // Stop what is running; with P25 on, fetch the reflector list meanwhile so it is ready.
            request({settings.p25_enabled ? Command::Refresh : Command::Stop, settings, paths});
        }
        return;
    }

    started_ = true;
    status_.engine = EngineState::Starting;
    ++status_.revision;

    if (demo_) {
        demo_start_ = std::chrono::steady_clock::now();
        demo_step_ = 0;
        return;
    }
    request({Command::Run, settings, paths, keep_dapnet});
}

void Engine::stop() {
    const bool was_started = started_;
    started_ = false;
    ui_dapnet_key_.clear();
    if (!demo_) request({Command::Stop, {}, {}});
    if (!was_started) return;
    status_.engine = EngineState::Stopped;
    status_.modem = ModemState::Unknown;
    status_.net = NetState::Off;
    status_.active = {};
    status_.mode = "idle";
    status_.p25_running = false;
    status_.dapnet_running = false;
    ++status_.revision;
}

void Engine::request(Command command) {
    {
        std::lock_guard<std::mutex> lock(control_mutex_);
        command.generation = ++generation_;
        accept_ = false;
        keep_dapnet_ = command.keep_dapnet;
        signal_stop(command.keep_dapnet);   // the old run starts closing now, not when the control thread gets to it
        commands_.clear();
        commands_.push_back(std::move(command));
    }
    {
        // What the old run reported and the UI has not shown yet belongs to it: drop it.
        std::lock_guard<std::mutex> lock(mutex_);
        const bool keep = keep_dapnet_;
        pending_.erase(std::remove_if(pending_.begin(), pending_.end(),
                                      [keep](const Message& m) { return !(keep && from_dapnet(m.topic, m.text)); }),
                       pending_.end());
    }
    control_cv_.notify_one();
}

void Engine::signal_stop(bool keep_dapnet) {
    stop_ = true;
    refresh_stop_ = true;
    MMDVMHostRequestStop();
    P25GatewayRequestStop();
    if (!keep_dapnet) {
        dapnet_stop_ = true;
        DAPNETGatewayRequestStop();
    }
}

void Engine::stop_dapnet() {
    dapnet_stop_ = true;
    DAPNETGatewayRequestStop();
    if (dapnet_thread_.joinable()) dapnet_thread_.join();
    dapnet_key_.clear();
}

void Engine::join_all() {
    if (refresh_thread_.joinable()) refresh_thread_.join();
    if (thread_.joinable()) thread_.join();
    for (auto& thread : gateway_threads_) {
        if (thread.joinable()) thread.join();
    }
    gateway_threads_.clear();
    MMDVMHostSetEventSink(nullptr, nullptr);
}

void Engine::control_loop() {
    for (;;) {
        Command command;
        {
            std::unique_lock<std::mutex> lock(control_mutex_);
            control_cv_.wait(lock, [this] { return !commands_.empty() || quit_; });
            if (commands_.empty()) return;   // quitting, with nothing left to stop
            command = std::move(commands_.front());
            commands_.clear();
        }

        // The slow part: wait for the old run to close, however long it takes. DAPNET stays up only when it is
        // running with exactly the settings wanted and nothing has asked it to stop since.
        const bool keep_dapnet = command.kind == Command::Run && command.keep_dapnet && !quit_ && !dapnet_stop_ &&
                                 dapnet_thread_.joinable() &&
                                 dapnet_key_ == dapnet_key(command.settings, command.paths.dapnet_ini);
        signal_stop(keep_dapnet);
        join_all();
        if (!keep_dapnet) stop_dapnet();

        std::lock_guard<std::mutex> lock(control_mutex_);
        // A newer command came while waiting: it replaces this one.
        if (command.generation != generation_ || !commands_.empty()) continue;
        if (command.kind == Command::Stop || quit_) g_gateway_engine = nullptr;
        else launch(command);
    }
}

// On the control thread, with control_mutex_ held, after join_all().
void Engine::launch(const Command& command) {
    const Settings& settings = command.settings;
    const Paths& paths = command.paths;
    accept_ = true;

    if (command.kind == Command::Refresh) {
        refresh_stop_ = false;
        refresh_thread_ = std::thread([this, hosts = paths.p25.hosts_json, callsign = settings.callsign] {
            refresh_dvref_p25_hosts(hosts, callsign, refresh_stop_, [](const std::string&) {});
        });
        return;
    }

    stop_ = false;
    {
        std::lock_guard<std::mutex> lock(g_network_mutex);
        g_network_settings = settings;
    }
    MMDVMHostSetEventSink(&Engine::event_sink, this);
    g_gateway_engine = this;
    if (settings.p25_enabled) {
        Gateway p25{"P25", &p25gw_main, &P25GatewayResetStop, paths.gateway_ini,
                    [settings, paths](std::string& error) {
                        return write_p25_gateway_ini(paths.gateway_ini, settings, paths.p25, error);
                    }};
        // Bring the reflector list up to date from DVRef first (when it is due), so the gateway starts with it.
        gateway_threads_.emplace_back([this, p25, settings, paths] {
            refresh_dvref_p25_hosts(paths.p25.hosts_json, settings.callsign, stop_,
                                    [](const std::string& line) { CardSpotGatewayEvent("DVRef", "log", line.c_str()); });
            run_gateway(p25, stop_);
        });
    }
    if (settings.dmr_enabled || settings.p25_enabled) {
        // Bring the callsign list up to date (when it is due) beside the hotspot, not before it: MMDVMHost and
        // P25Gateway start with the list they have and reread it every 24 hours and on every restart.
        gateway_threads_.emplace_back([this, id_file = paths.id_file] {
            auto log = [](const std::string& line) { CardSpotGatewayEvent("IDs", "log", line.c_str()); };
            if (!id_file.empty()) refresh_dmr_ids(id_file, stop_, log);
            if (stop_) return;
            const std::string what = describe_dmr_ids(id_file);
            if (!what.empty()) log("DMR IDs: using " + what);
        });
    }
    if (settings.pocsag_enabled && !dapnet_thread_.joinable()) {
        dapnet_stop_ = false;
        dapnet_key_ = dapnet_key(settings, paths.dapnet_ini);
        dapnet_thread_ = std::thread([this, settings, paths] {
            run_gateway(Gateway{"DAPNET", &dapgw_main, &DAPNETGatewayResetStop, paths.dapnet_ini,
                                [settings, paths](std::string& error) {
                                    return write_dapnet_gateway_ini(paths.dapnet_ini, settings, error);
                                }},
                        dapnet_stop_);
        });
    }
    thread_ = std::thread(&Engine::run_thread, this, settings, paths);
}

bool Engine::wait_or_stop(int milliseconds, const std::atomic<bool>& stop) {
    for (int waited = 0; waited < milliseconds && !stop; waited += 100) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return stop;
}

void Engine::run_gateway(Gateway gateway, std::atomic<bool>& stop) {
    const std::string name = gateway.name;
    while (!stop) {
        std::string error;
        if (!gateway.write_ini(error)) {
            post("app", "problem:" + name + " gateway: " + error);
            if (wait_or_stop(5000, stop)) break;
            continue;
        }
        gateway.reset_stop();
        if (stop) break;
        post("app", "gw-up:" + name);
        std::string program = name + "Gateway";
        std::string ini = gateway.ini;
        char* argv[] = {program.data(), ini.data(), nullptr};
        gateway.main(2, argv);
        post("app", "gw-down:" + name);
        if (wait_or_stop(5000, stop)) break;
    }
}

void Engine::run_thread(Settings settings, Paths paths) {
    const std::string& ini_path = paths.ini;
    const std::string& id_file = paths.id_file;
    while (!stop_) {
        const std::string port = choose_modem(settings.modem_port);
        if (port.empty()) {
            post("app", "nomodem");
            if (wait_or_stop(3000, stop_)) break;
            continue;
        }

        std::string error;
        if (!write_ini(ini_path, settings, port, id_file, error)) {
            post("app", "problem:" + error);
            if (wait_or_stop(5000, stop_)) break;
            continue;
        }

        // The bridge only listens to its settings console before MMDVMHost has the modem, so the OLED's way up
        // goes now. A modem that isn't the bridge just doesn't answer (and ignores the text).
        if (settings.oled_rotate >= 0) {
            const std::string rotate_error = bridge_set(port, "rotate", settings.oled_rotate == 180 ? "180" : "0");
            if (!rotate_error.empty()) std::fprintf(stderr, "CardSpot: OLED rotation not set: %s\n", rotate_error.c_str());
        }

        post("app", "starting:" + port);
        MMDVMHostResetStop();
        if (stop_) break;
        {
            CMMDVMHost host(ini_path);
            host.run();
        }
        ::LogFinalise();

        if (stop_) break;
        post("app", "ended");
        if (wait_or_stop(5000, stop_)) break;
    }
}

std::vector<ModemPort> Engine::find_modems() {
    std::vector<ModemPort> ports;
    std::error_code ec;

#if defined(__APPLE__)
    // macOS: USB serial ports appear as /dev/cu.usbmodem<serial> (CDC ACM, such as the ESP32-S3 bridge or an STM32
    // modem) or /dev/cu.usbserial-<serial> (a USB-to-serial chip). The cu. device opens without waiting for carrier.
    for (const auto& entry : std::filesystem::directory_iterator("/dev", ec)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("cu.usbmodem", 0) == 0 || name.rfind("cu.usbserial", 0) == 0) {
            ports.push_back({entry.path().string(), name.substr(3)});
        }
    }
    std::sort(ports.begin(), ports.end(), [](const ModemPort& a, const ModemPort& b) { return a.path < b.path; });
    // CDC ACM (usbmodem) first: the bridge and native USB modems.
    std::stable_sort(ports.begin(), ports.end(), [](const ModemPort& a, const ModemPort& b) {
        return contains(a.path, "usbmodem") && !contains(b.path, "usbmodem");
    });
    return ports;
#endif

    const std::filesystem::path by_id("/dev/serial/by-id");
    if (std::filesystem::is_directory(by_id, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(by_id, ec)) {
            const std::string name = entry.path().filename().string();
            std::string label = name;
            if (label.rfind("usb-", 0) == 0) label = label.substr(4);
            const auto cut = label.find('_');
            if (cut != std::string::npos) label = label.substr(0, cut);
            ports.push_back({entry.path().string(), label});
        }
    }

    // Ports without a by-id name (or a system without udev's links).
    if (ports.empty()) {
        for (const char* prefix : {"/dev/ttyACM", "/dev/ttyUSB"}) {
            for (int index = 0; index < 8; ++index) {
                const std::string path = std::string(prefix) + std::to_string(index);
                if (std::filesystem::exists(path, ec)) {
                    ports.push_back({path, path.substr(5)});
                }
            }
        }
    }

    // The bridge first, then anything that looks like an MMDVM modem.
    auto rank = [](const ModemPort& port) {
        if (contains(port.path, "BRIDGE")) return 0;
        if (contains(port.path, "MMDVM") || contains(port.path, "STM")) return 1;
        return 2;
    };
    std::stable_sort(ports.begin(), ports.end(),
                     [&](const ModemPort& a, const ModemPort& b) { return rank(a) < rank(b); });
    return ports;
}

void register_modem_port(const std::string& scheme, ModemPortMaker maker) {
    std::lock_guard<std::mutex> lock(g_port_mutex);
    g_port_makers.emplace_back(scheme, std::move(maker));
}

std::string Engine::choose_modem(const std::string& setting) {
    if (port_maker_for(setting).first) return setting;   // the app's own port: it reports itself whether it can open
    if (setting.rfind("ble:", 0) == 0) return choose_modem("auto");   // Bluetooth, in a build without it
    if (!setting.empty() && setting != "auto") {
        std::error_code ec;
        return std::filesystem::exists(setting, ec) ? setting : std::string();
    }
    const auto ports = find_modems();
    return ports.empty() ? std::string() : ports.front().path;
}

void Engine::poll() {
    if (demo_) {
        if (started_) demo_tick();
        return;
    }

    std::vector<Message> messages;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        messages.swap(pending_);
    }
    for (const auto& message : messages) {
        apply(message);
    }
    if (!messages.empty()) {
        ++status_.revision;
    }
}

void Engine::apply(const Message& message) {
    if (message.topic == "log") {
        apply_log(message.text);
    } else if (message.topic == "json") {
        apply_json(message.text);
    } else if (message.topic == "app") {
        apply_app(message.text);
    } else if (message.topic.rfind("gw:", 0) == 0) {
        // "gw:<gateway>:<topic>"
        const auto colon = message.topic.find(':', 3);
        const std::string gateway = message.topic.substr(3, colon - 3);
        const std::string topic = colon == std::string::npos ? std::string() : message.topic.substr(colon + 1);
        if (topic == "log") apply_gateway_log(gateway, message.text);
        else if (topic == "json") apply_gateway_json(gateway, message.text);
    }
}

void Engine::apply_app(const std::string& text) {
    if (text == "nomodem") {
        status_.engine = EngineState::Retrying;
        status_.modem = ModemState::NotFound;
        status_.net = NetState::Off;
        status_.problem = "No modem found: plug in the bridge";
    } else if (text.rfind("starting:", 0) == 0) {
        status_.engine = EngineState::Starting;
        status_.modem = ModemState::Opening;
        status_.modem_port = text.substr(9);
        status_.problem.clear();
    } else if (text == "ended") {
        status_.engine = EngineState::Retrying;
        status_.net = NetState::Off;
        status_.active = {};
        if (status_.problem.empty()) status_.problem = "Host stopped: retrying";
    } else if (text == "gw-up:P25") {
        status_.p25_running = true;
    } else if (text == "gw-down:P25") {
        status_.p25_running = false;
        status_.p25_link = "Gateway stopped";
    } else if (text == "gw-up:DAPNET") {
        status_.dapnet_running = true;
        status_.dapnet_link = "Connecting";
    } else if (text == "gw-down:DAPNET") {
        status_.dapnet_running = false;
        if (status_.dapnet_link == "Connecting" || status_.dapnet_link == "Logged in") status_.dapnet_link = "Gateway stopped";
    } else if (text.rfind("problem:", 0) == 0) {
        status_.engine = EngineState::Retrying;
        status_.problem = text.substr(8);
    }
}

namespace {
const char* const kModemLost = "Modem lost: reconnecting, check the hat's USB";
const char* const kBluetoothLost = "Modem lost: reconnecting over Bluetooth";
}

void Engine::append_log_file(const std::string& line) {
    if (log_file_.empty()) return;
    std::error_code ec;
    if (std::filesystem::file_size(log_file_, ec) > 1024U * 1024U && !ec) {
        std::filesystem::rename(log_file_, log_file_ + ".1", ec);   // keep one old file
    }
    std::ofstream out(log_file_, std::ios::app);
    if (out) out << line << '\n';
}

void Engine::apply_log(const std::string& line) {
    append_log_file(line);
    // MMDVMHost's lines are "L: YYYY-MM-DD HH:MM:SS.mmm text" with the time in UTC.
    std::string shown = line;
    std::string body = line;
    if (line.size() > 27 && line[1] == ':') {
        shown = line.substr(0, 1) + " " + line.substr(14, 8) + " " + line.substr(27);
        body = line.substr(27);
    }
    status_.log.push_back(shown);
    while (status_.log.size() > kMaxLog) status_.log.pop_front();

    const char level = line.empty() ? ' ' : line[0];

    // Keep the modem's warnings and errors in the journal, so a dropout can be traced afterwards.
    if (level == 'W' || level == 'E' || level == 'F') {
        std::fprintf(stdout, "MMDVM %s\n", line.c_str());
        std::fflush(stdout);
    }

    if (contains(body, "MMDVM protocol version: ")) {
        if (contains(body, "unsupported")) {
            status_.modem = ModemState::Error;
            status_.problem = "Modem not supported: update its firmware";
        } else {
            status_.modem = ModemState::Ready;
            status_.engine = EngineState::Running;
            const auto at = body.find("description: ");
            status_.modem_description = at == std::string::npos ? std::string() : body.substr(at + 13);
            status_.problem.clear();
        }
    } else if (contains(body, "Unable to read the firmware version")) {
        status_.modem = ModemState::Error;
        status_.problem = "Modem not answering: check the hat and bridge";
    } else if (contains(body, "No reply from the modem") || contains(body, "serial port") && contains(body, "has closed")
               || contains(body, "Error when reading from the modem")) {
        // The host thread is busy reopening the modem, so no call-end events will come: clear the calls,
        // or the last one stays on screen and hides this.
        status_.modem = ModemState::Error;
        status_.active = {};
        status_.problem = status_.modem_port.rfind("ble:", 0) == 0 ? kBluetoothLost : kModemLost;
    } else if (body.rfind("Bluetooth: ", 0) == 0) {
        // The desktop app's Bluetooth LE modem link (it reports in plain words, after this prefix): progress
        // (looking, pairing, connected) as messages, failures as errors.
        status_.modem = level == 'E' || level == 'F' ? ModemState::Error : ModemState::Opening;
        status_.active = {};
        status_.problem = body.substr(11);
        if (!status_.problem.empty() && status_.problem[0] >= 'a' && status_.problem[0] <= 'z')
            status_.problem[0] = char(status_.problem[0] - 'a' + 'A');
    } else if (contains(body, "Cannot open device") || (body.rfind("Cannot ", 0) == 0 && contains(body, "/dev/"))) {
        status_.modem = ModemState::Error;
        status_.active = {};
        if (status_.problem != kModemLost && status_.problem != kBluetoothLost) status_.problem = "Can't open the modem: check the port";
    } else if (contains(body, "Opening DMR Network")) {
        status_.net = NetState::Connecting;
    } else if (contains(body, "Logged into the master successfully")) {
        status_.net = NetState::Connected;
        if (status_.modem == ModemState::Ready) status_.problem.clear();
    } else if (contains(body, "Login to the master has failed")) {
        status_.net = NetState::LoginFailed;
        status_.problem = "Login refused: check the ID and password";
    } else if (contains(body, "Unable to resolve the address")) {
        status_.net = NetState::Error;
        status_.problem = "Can't find the server: no internet?";
    } else if (contains(body, "Connection to the master has timed out") || contains(body, "Socket has failed")
               || contains(body, "Master is closing down")) {
        status_.net = NetState::Connecting;
    } else if (contains(body, "Closing DMR Network")) {
        status_.net = NetState::Off;
    } else if (level == 'E' || level == 'F') {
        status_.problem = body.substr(0, 60);
    }
}

void Engine::apply_json(const std::string& text) {
    const auto json = nlohmann::json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object()) {
        return;
    }

    if (json.contains("MMDVM")) {
        const auto& mmdvm = json["MMDVM"];
        if (mmdvm.contains("mode") && mmdvm["mode"].is_string()) {
            status_.mode = mmdvm["mode"].get<std::string>();
            if (status_.mode == "error") {
                status_.modem = ModemState::Error;
                status_.active = {};
                if (status_.problem != kModemLost && status_.problem != kBluetoothLost) status_.problem = "Modem error: see the log";
            } else if (status_.modem == ModemState::Error && status_.mode == "idle") {
                status_.modem = ModemState::Ready;
                status_.problem.clear();
            }
        }
        return;
    }

    if (json.contains("BER")) {
        const auto& ber = json["BER"];
        const int slot = ber.value("slot", 0);
        if (ber.value("mode", "") == "P25" && status_.active[0] && ber.contains("value") && ber["value"].is_number()) {
            status_.calls[0].ber = ber["value"].get<float>();
        } else if (slot >= 1 && slot <= 2 && status_.active[slot] && ber.contains("value") && ber["value"].is_number()) {
            status_.calls[slot].ber = ber["value"].get<float>();
        }
        return;
    }

    if (json.contains("POCSAG")) {
        const auto& pocsag = json["POCSAG"];
        // One event per page sent, then one with functional "end" when the batch is over.
        if (pocsag.value("functional", "") != "end") {
            add_page(static_cast<uint32_t>(pocsag.value("ric", 0)), pocsag.value("message", ""));
        }
        return;
    }

    if (json.contains("P25")) {
        const auto& p25 = json["P25"];
        const std::string action = p25.value("action", "");
        if (action == "start" || action == "late_entry") {
            Call call;
            call.slot = 0;
            call.p25 = true;
            call.network = p25.value("source", "") == "network";
            call.src_id = static_cast<uint32_t>(p25.value("src_id", 0));
            call.src = p25.value("src_info", "");
            if (call.src.empty()) call.src = std::to_string(call.src_id);
            call.name = p25.value("src_name", "");
            call.group = p25.value("group", "yes") == "yes";
            call.dst_id = static_cast<uint32_t>(p25.value("dst_id", 0));
            call.started = std::chrono::steady_clock::now();
            status_.calls[0] = call;
            status_.active[0] = true;
        } else if (action == "end" || action == "lost") {
            finish_call(0, p25.value("duration", 0.0f), p25.value("ber", 0.0f), p25.value("loss", 0.0f));
        }
        return;
    }

    if (!json.contains("DMR")) {
        return;
    }
    const auto& dmr = json["DMR"];
    const int slot = dmr.value("slot", 0);
    if (slot < 1 || slot > 2) {
        return;
    }
    const std::string action = dmr.value("action", "");

    if (action == "start" || action == "late_entry") {
        Call call;
        call.slot = slot;
        call.network = dmr.value("source", "") == "network";
        call.src_id = static_cast<uint32_t>(dmr.value("src_id", 0));
        call.src = dmr.value("src_info", "");
        if (call.src.empty()) call.src = std::to_string(call.src_id);
        call.name = dmr.value("src_name", "");
        call.group = dmr.value("group", "yes") == "yes";
        call.dst_id = static_cast<uint32_t>(dmr.value("dst_id", 0));
        call.started = std::chrono::steady_clock::now();
        status_.calls[slot] = call;
        status_.active[slot] = true;
    } else if (action == "end" || action == "lost" || action == "timeout") {
        finish_call(slot, dmr.value("duration", 0.0f), dmr.value("ber", 0.0f), dmr.value("loss", 0.0f));
    }
}

void Engine::apply_gateway_log(const std::string& gateway, const std::string& line) {
    // The gateways' lines look like MMDVMHost's; they go in the same log, marked with the gateway's name.
    append_log_file(gateway + " " + line);
    std::string shown = line;
    std::string body = line;
    if (line.size() > 27 && line[1] == ':') {
        shown = line.substr(0, 1) + " " + line.substr(14, 8) + " " + gateway + " " + line.substr(27);
        body = line.substr(27);
    }
    status_.log.push_back(shown);
    while (status_.log.size() > kMaxLog) status_.log.pop_front();

    unsigned int count = 0;
    if (std::sscanf(body.c_str(), "Loaded %u P25 reflectors", &count) == 1) {
        status_.p25_reflectors = static_cast<int>(count);
    }
}

void Engine::apply_gateway_json(const std::string& gateway, const std::string& text) {
    const auto json = nlohmann::json::parse(text, nullptr, false);
    if (json.is_discarded() || !json.is_object() || !json.contains("link")) {
        return;
    }
    const auto& link = json["link"];
    const std::string action = link.value("action", "");
    if (gateway == "DAPNET") {
        const std::string reason = link.value("reason", "");
        if (action == "linking") {
            status_.dapnet_link = "Logged in";
        } else if (action == "failed") {
            status_.dapnet_link = reason == "auth" ? "Login refused: check the auth key" : "Can't reach DAPNET";
        } else if (action == "unlinked") {
            status_.dapnet_link = reason == "lost" ? "Connection lost: reconnecting" : "Not connected";
        }
        return;
    }
    const int tg = link.value("talkgroup", 0);
    if (action == "linking" || action == "relinking") {
        status_.p25_link = "TG " + std::to_string(tg);
    } else if (action == "unlinked") {
        status_.p25_link = "Not linked";
    } else if (action == "failed") {
        status_.p25_link = "TG " + std::to_string(tg) + " not in the list";
    }
}

// DAPNET's own broadcasts, which the hotspot still sends (pagers set their clocks and fill their news slots from
// them) but which are not messages to anyone: the time on RICs 200-224 (Skyper, Alphapoc, Swissphone and others,
// "YYYYMMDDHHMMSS..." or "XTIME=..."), Skyper's activation on 8 and its rubric names and news on 2504, 4512 and 4520.
static bool is_dapnet_system_page(uint32_t ric, const std::string& text) {
    switch (ric) {
        case 8: case 200: case 208: case 216: case 224: case 2504: case 4512: case 4520: return true;
        default: break;
    }
    return text.rfind("YYYYMMDDHHMMSS", 0) == 0 || text.rfind("XTIME=", 0) == 0;
}

void Engine::add_page(uint32_t ric, const std::string& text) {
    if (is_dapnet_system_page(ric, text)) return;
    Call page;
    page.page = true;
    page.network = true;
    page.dst_id = ric;
    page.text = text;
    page.ended = std::chrono::system_clock::now();
    status_.heard.push_front(page);
    while (status_.heard.size() > kMaxHeard) status_.heard.pop_back();
    ++status_.pages_sent;
}

void Engine::finish_call(int slot, float duration, float ber, float loss) {
    if (!status_.active[slot]) {
        return;
    }
    Call call = status_.calls[slot];
    status_.active[slot] = false;
    if (duration <= 0.0f) {
        duration = std::chrono::duration<float>(std::chrono::steady_clock::now() - call.started).count();
    }
    call.duration_s = duration;
    call.ber = ber;
    call.loss = loss;
    call.ended = std::chrono::system_clock::now();
    if (call.network && duration < kKerchunkSeconds) return;   // a kerchunk: not worth a line

    // One line per station and talkgroup: a new call replaces the older line.
    auto& heard = status_.heard;
    heard.erase(std::remove_if(heard.begin(), heard.end(),
                               [&](const Call& old) {
                                   return !old.page && old.p25 == call.p25 && old.src_id == call.src_id
                                       && old.dst_id == call.dst_id && old.group == call.group;
                               }),
                heard.end());
    heard.push_front(call);
    while (heard.size() > kMaxHeard) heard.pop_back();
}

void Engine::demo_tick() {
    const auto now = std::chrono::steady_clock::now();
    const auto seconds = std::chrono::duration<float>(now - demo_start_).count();

    if (demo_step_ == 0) {
        status_.engine = EngineState::Running;
        status_.modem = ModemState::Ready;
        status_.net = NetState::Connected;
        status_.modem_port = "/dev/serial/by-id/usb-ESP32-S3-BRIDGE_ESP32-S3-BRIDGE_DEMO-if00";
        status_.modem_description = "MMDVM_HS_Dual_Hat-v1.6.1 (demo)";
        status_.mode = "DMR";
        const auto ago = [](int minutes) {
            return std::chrono::system_clock::now() - std::chrono::minutes(minutes);
        };
        status_.heard.clear();
        const struct { const char* src; const char* name; uint32_t id; uint32_t tg; bool net; float dur; float ber; int ago; } heard[] = {
            // Callsigns and IDs that nobody holds in the RadioID list: these end up in the README's pictures.
            {"EA3XYZ", "Marta", 2140001, 91, true, 12.4f, 0.0f, 1},
            {"2E0ABC", "Sarah", 2340002, 2350, false, 6.2f, 0.4f, 3},
            {"G4DEF", "Peter", 2340003, 91, true, 41.0f, 0.0f, 7},
            {"VK2DEF", "Bruce", 5050001, 91, true, 22.6f, 0.0f, 9},
            {"MW0GHI", "Rhys", 2340004, 2355, true, 8.8f, 0.0f, 15},
            {"PA0XYZ", "Joost", 2040001, 91, true, 31.2f, 0.0f, 18},
            {"EI0XYZ", "Aoife", 2729990, 2350, true, 17.5f, 0.0f, 22},
            {"G0XYZ", "Dave", 2340001, 2350, true, 54.3f, 0.0f, 26},
        };
        status_.p25_running = true;
        status_.p25_link = "TG 10200";
        status_.p25_reflectors = 312;
        status_.dapnet_running = true;
        status_.dapnet_link = "Logged in";
        status_.pages_sent = 14;
        for (const auto& entry : heard) {
            Call call;
            call.slot = 2;
            call.src = entry.src;
            call.name = entry.name;
            call.src_id = entry.id;
            call.dst_id = entry.tg;
            call.network = entry.net;
            call.duration_s = entry.dur;
            call.ber = entry.ber;
            call.ended = ago(entry.ago);
            status_.heard.push_back(call);
        }
        Call p25;
        p25.p25 = true;
        p25.src = "2E0DEF";
        p25.name = "Ian";
        p25.src_id = 2340006;
        p25.dst_id = 10200;
        p25.network = true;
        p25.duration_s = 18.0f;
        p25.ended = ago(2);
        status_.heard.insert(status_.heard.begin() + 1, p25);
        Call page;
        page.page = true;
        page.network = true;
        page.dst_id = 1234567;
        page.text = "Net tonight 2000 on TG 2350";
        page.ended = ago(4);
        status_.heard.insert(status_.heard.begin() + 2, page);
        Call live;
        live.slot = 2;
        live.network = true;
        live.src = "GM4JKL";
        live.name = "Alasdair";
        live.src_id = 2340005;
        live.dst_id = 2350;
        live.started = now - std::chrono::seconds(4);
        status_.calls[2] = live;
        status_.active[2] = true;
        status_.log = {
            "M 18:00:01 MMDVM-Host-20261028 is starting",
            "I 18:00:01 Opening the MMDVM",
            "I 18:00:02 MMDVM protocol version: 1, description: MMDVM_HS_Dual_Hat-v1.6.1 (demo)",
            "M 18:00:02 DMR, Opening DMR Network (direct to the master)",
            "M 18:00:03 DMR, Logged into the master successfully",
            "M 18:00:04 P25, Linked to reflector 10200",
            "M 18:00:05 DAPNET Logged in as m0abc",
            "M 18:00:19 DMR Slot 2, received network voice header from EA3XYZ to TG 91",
            "M 18:00:32 DMR Slot 2, received network end of voice transmission, 12.4 seconds",
            "M 18:00:41 DMR Slot 2, received network voice header from GM4JKL to TG 2350",
        };
        demo_step_ = 1;
        ++status_.revision;
    }
    (void)seconds;
}

} // namespace hotspot
