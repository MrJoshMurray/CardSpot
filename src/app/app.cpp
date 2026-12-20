/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "app.h"

#include "application_config.h"
#include "asset_manager.h"
#include "base_viewmodel.h"
#include "greetz.h"
#include "help_popup.h"
#include "hotspot/hotspot_engine.h"
#include "hotspot/hotspot_settings.h"
#include "linux_input.h"
#include "logger.h"
#include "screen_manager.h"
#include "screenshot_service.h"
#include "backlight.h"
#include "theme.h"
#include "toast.h"

#include <algorithm>
#include <atomic>
#include <csignal>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <thread>

#if USE_DESKTOP
#include "desktop_simulator_frame.h"
#endif

#if !USE_DESKTOP
#if APP_USE_DRM
#include "src/drivers/display/drm/lv_linux_drm.h"
#else
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif
#endif

#ifndef APP_FRAMEBUFFER_DEVICE
#define APP_FRAMEBUFFER_DEVICE "/dev/fb0"
#endif

#ifndef APP_DRM_DEVICE
#define APP_DRM_DEVICE "/dev/dri/card0"
#endif

#ifndef APP_DRM_CONNECTOR_ID
#define APP_DRM_CONNECTOR_ID -1
#endif

#ifndef APP_CONFIG_FILE
#define APP_CONFIG_FILE "cardspot.conf"
#endif

namespace app {
namespace {

constexpr const char* kAppDir = "cardspot";

void quit_requested_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* running = static_cast<bool*>(lv_observer_get_user_data(observer));
    if (running && lv_subject_get_int(subject)) {
        *running = false;
    }
}

struct DarkModePersistence {
    std::string config_path;
    bool last_dark_mode;
    ApplicationConfig settings;
};

// The per-user directory for the app's own files: ~/.config/cardspot (or $XDG_CONFIG_HOME).
std::filesystem::path user_dir() {
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME")) {
        const std::filesystem::path root(xdg);
        if (!root.empty() && root.is_absolute()) return root / kAppDir;
    }
    if (const char* home = std::getenv("HOME")) {
        const std::filesystem::path root(home);
        if (!root.empty() && root.is_absolute()) return root / ".config" / kAppDir;
    }
    return std::filesystem::path(".") / kAppDir;
}

void persist_dark_mode_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* persistence = static_cast<DarkModePersistence*>(lv_observer_get_user_data(observer));
    if (!persistence) {
        return;
    }
    const bool dark_mode = lv_subject_get_int(subject) != 0;
    if (dark_mode == persistence->last_dark_mode) {
        return;
    }
    persistence->last_dark_mode = dark_mode;
    persistence->settings.dark_mode = dark_mode;
    std::string error;
    if (!save_application_config(persistence->config_path, persistence->settings, error)) {
        LOG_WARN("failed to save config {}: {}", persistence->config_path, error);
    }
}

// SIGTERM, SIGINT or SIGHUP (the launcher closing the app, Ctrl-C): leave the loop and tidy up, so the hotspot
// stops cleanly and a dimmed backlight is put back.
std::atomic<bool> g_stop_signal{false};
void on_stop_signal(int) { g_stop_signal = true; }

bool printable(uint32_t key) {
    return key >= 32 && key < 127;
}

class ShortcutController {
public:
    ShortcutController(viewmodel::BaseViewModel& view_model, AssetManager& assets, std::function<bool()> on_settings_saved,
                       std::function<void()> on_swap_mode, std::function<bool()> on_key)
        : view_model_(view_model),
          on_settings_saved_(std::move(on_settings_saved)),
          on_swap_mode_(std::move(on_swap_mode)),
          on_key_(std::move(on_key)),
          toast_(std::make_unique<view::widgets::Toast>(lv_layer_top(), view_model, assets)),
          help_popup_(std::make_unique<view::widgets::HelpPopup>(lv_layer_top(), view_model, assets)),
          greetz_(std::make_unique<view::widgets::Greetz>(lv_layer_top())) {
        toast_->build();
        help_popup_->build();
        greetz_->build();
        platform::set_global_key_listener(global_key_listener, this);
        platform::set_key_release_listener(key_release_listener, this);
    }

    ~ShortcutController() {
        platform::clear_key_release_listener(key_release_listener, this);
        platform::clear_global_key_listener(global_key_listener, this);
    }

    void show_greetz() { greetz_->show(); }

    void show(const std::string& text, view::widgets::ToastTone tone = view::widgets::ToastTone::Default,
              uint32_t ms = 2200) {
        toast_->show(text, tone, ms);
    }

private:
    bool handle_settings_key(uint32_t key) {
        if (view_model_.settings_editing()) {
            if (key == LV_KEY_ENTER) {
                const std::string error = view_model_.settings_commit_edit();
                if (!error.empty()) toast_->show(error, view::widgets::ToastTone::Warning, 2500);
            } else if (key == LV_KEY_ESC) {
                view_model_.settings_cancel_edit();
            } else if (key == LV_KEY_BACKSPACE || key == LV_KEY_DEL) {
                view_model_.settings_backspace();
            } else if (key == LV_KEY_UP || key == LV_KEY_DOWN) {
                view_model_.settings_pick_move(key == LV_KEY_UP ? -1 : 1);
            } else if (key == LV_KEY_LEFT || key == LV_KEY_RIGHT) {
                view_model_.settings_pick_move(key == LV_KEY_LEFT ? -6 : 6);
            } else if (printable(key)) {
                view_model_.settings_type(static_cast<char>(key));
            }
            return true;
        }

        const bool up = key == LV_KEY_UP || key == 'f' || key == 'F';
        const bool down = key == LV_KEY_DOWN || key == 'x' || key == 'X';
        const bool left = key == LV_KEY_LEFT || key == 'z' || key == 'Z';
        const bool right = key == LV_KEY_RIGHT || key == 'c' || key == 'C';
        if (up || down) {
            view_model_.settings_select(up ? -1 : 1);
        } else if (left || right) {
            view_model_.settings_adjust(left ? -1 : 1);
        } else if (key == LV_KEY_ENTER) {
            view_model_.settings_begin_edit();
        } else if (key == LV_KEY_ESC) {
            if (view_model_.close_settings()) {
                const bool restarted = on_settings_saved_();
                toast_->show(restarted ? "Saved: restarting the hotspot" : "Saved", view::widgets::ToastTone::Success, 2200);
            }
        } else if (key == 'u' || key == 'U') {
            view_model_.set_dark_mode(true);
        } else if (key == 'i' || key == 'I') {
            view_model_.set_dark_mode(false);
        }
        return true;
    }

    bool handle_key(uint32_t key, bool long_pressed) {
        // Any key counts as activity; a key that wakes a dimmed screen does nothing else.
        if (on_key_ && on_key_()) return true;
        if (key == platform::kKeyPrintScreen) {
            if (!long_pressed) {
                const auto result = platform::screenshot::capture_active_screen();
                if (result.success) {
                    LOG_INFO("screenshot saved: {}", result.path);
                    toast_->show_highlighted("Saved to ", result.path, "", view::widgets::ToastTone::Success, 5200, true);
                } else {
                    LOG_WARN("screenshot failed: {}", result.error);
                    toast_->show("Screenshot failed: " + result.error, view::widgets::ToastTone::Error, 3200);
                }
            }
            return true;
        }

        // F12: the greetz demo, which takes every key until ESC.
        if (greetz_->visible()) {
            if (key == LV_KEY_ESC && !long_pressed) greetz_->hide();
            else if (key == platform::kKeyMute && !long_pressed) greetz_->toggle_music();
            else if (key == platform::kKeyVolumeDown) greetz_->change_volume(-1);
            else if (key == platform::kKeyVolumeUp) greetz_->change_volume(1);
            return true;
        }
        if (key == platform::kKeyF12 && !long_pressed) {
            toast_->hide();
            if (help_popup_->visible()) help_popup_->hide();
            greetz_->show();
            return true;
        }

        const bool settings_page = view_model_.current_page() == model::AppPage::Settings;
        const bool typing = settings_page && view_model_.settings_editing();

        if ((key == platform::kKeyHelp || ((key == 'h' || key == 'H') && !typing)) && !long_pressed) {
            toast_->hide();
            if (help_popup_->visible()) help_popup_->hide();
            else help_popup_->show(view_model_.current_page());
            return true;
        }

        if (help_popup_->visible()) {
            if (key == LV_KEY_ESC && !long_pressed) help_popup_->hide();
            return true;
        }

        if (settings_page) {
            return long_pressed ? true : handle_settings_key(key);
        }

        if (key == LV_KEY_ESC) {
            if (long_pressed) {
                if (exit_key_pressed_ == key && exit_armed_) {
                    toast_->hide();
                    view_model_.request_quit();
                }
            } else {
                exit_key_pressed_ = key;
                exit_armed_ = true;
                toast_->show_persistent_highlighted("Hold ", "ESC", " to exit", view::widgets::ToastTone::Warning);
            }
            return true;
        }

        if (long_pressed) return false;

        if (key == 'u' || key == 'U') {
            view_model_.set_dark_mode(true);
            return true;
        }
        if (key == 'i' || key == 'I') {
            view_model_.set_dark_mode(false);
            return true;
        }
        if (key == 'm' || key == 'M') {
            on_swap_mode_();
            return true;
        }
        if (view_model_.current_page() == model::AppPage::Log) {
            const bool up = key == LV_KEY_UP || key == 'f' || key == 'F';
            const bool down = key == LV_KEY_DOWN || key == 'x' || key == 'X';
            if (up || down) {
                view_model_.log_scroll(up ? 1 : -1);
                return true;
            }
        }
        // 4 to 8 fall through to the navigation bar.
        return false;
    }

    void handle_release(uint32_t key) {
        if (key != exit_key_pressed_) return;
        if (exit_armed_) {
            toast_->hide();
            // A short press of ESC goes back to the Status page.
            if (view_model_.current_page() != model::AppPage::Status) view_model_.show_page(model::AppPage::Status);
        }
        exit_key_pressed_ = 0;
        exit_armed_ = false;
    }

    static bool global_key_listener(uint32_t key, const char*, bool long_pressed, void* user_data) {
        auto* controller = static_cast<ShortcutController*>(user_data);
        return controller && controller->handle_key(key, long_pressed);
    }

    static void key_release_listener(uint32_t key, const char*, void* user_data) {
        auto* controller = static_cast<ShortcutController*>(user_data);
        if (controller) controller->handle_release(key);
    }

    viewmodel::BaseViewModel& view_model_;
    std::function<bool()> on_settings_saved_;   // returns true if the hotspot restarted
    std::function<void()> on_swap_mode_;   // M: DMR <-> P25
    std::function<bool()> on_key_;         // returns true if the key only woke the screen
    std::unique_ptr<view::widgets::Toast> toast_;
    std::unique_ptr<view::widgets::HelpPopup> help_popup_;
    std::unique_ptr<view::widgets::Greetz> greetz_;
    uint32_t exit_key_pressed_{0};
    bool exit_armed_{false};
};

#if !USE_DESKTOP
lv_display_t* init_device_display() {
#if APP_USE_DRM
    auto* display = lv_linux_drm_create();
    if (!display) {
        return nullptr;
    }
    if (lv_linux_drm_set_file(display, APP_DRM_DEVICE, APP_DRM_CONNECTOR_ID) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }
    platform::init_key_input(display);
    return display;
#else
    auto* display = lv_linux_fbdev_create();
    if (!display) {
        return nullptr;
    }
    if (lv_linux_fbdev_set_file(display, APP_FRAMEBUFFER_DEVICE) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }
    platform::init_key_input(display);
    return display;
#endif
}
#endif

} // namespace

int Application::run() {
    logger::Logger::init();
    logger::Logger::set_tag("cardspot");

    lv_init();

    AssetManager assets;
    for (const auto& root : assets.roots()) {
        LOG_INFO("asset root: {}", root.string());
    }

    viewmodel::BaseViewModel view_model;

    // Files: the theme in cardspot.conf, the hotspot settings in settings.conf, and the generated ini.
    const std::filesystem::path dir = user_dir();
    const std::string app_config_path = (dir / "cardspot.conf").string();
    const std::string settings_path = (dir / "settings.conf").string();
    const std::string ini_path = (dir / "MMDVM-Host.ini").string();

    ApplicationConfig config;
    std::string config_error;
    const std::string config_to_load = std::filesystem::exists(app_config_path) ? app_config_path : APP_CONFIG_FILE;
    if (load_application_config(config_to_load, config, config_error)) {
        view_model.set_dark_mode(config.dark_mode);
    } else {
        LOG_WARN("failed to load config {}: {}; using defaults", config_to_load, config_error);
    }

    hotspot::Settings settings;
    std::string settings_error;
    if (!hotspot::load_settings(settings_path, settings, settings_error)) {
        LOG_INFO("settings: {} ({})", settings_error, settings_path);
    }
    view_model.set_settings(settings);

    // The DMR ID list lives in the user directory, where the hotspot keeps it up to date (see dmr_ids.h). The
    // first time, it starts as a copy of the one installed with the app, so callsigns show even before a download.
    const std::string id_file = (dir / "DMRIds.dat").string();
    {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        if (!std::filesystem::exists(id_file, ec)) {
            const auto bundled = assets.resolve("data/DMRIds.dat");
            if (!bundled.empty()) std::filesystem::copy_file(bundled, id_file, ec);
            if (ec) LOG_WARN("could not copy the bundled DMR ID list: {}", ec.message());
        }
    }
    LOG_INFO("DMR ID file: {}", id_file);

#if USE_DESKTOP
    DesktopSimulatorFrame simulator_frame(assets);
    auto* display = simulator_frame.display();
#else
    auto* display = init_device_display();
#endif
    if (!display) {
        LOG_ERROR("failed to initialize display");
        return 1;
    }

    auto* standard_font = assets.load_standard_font(14);
    view::apply_lvgl_theme(display, view_model.is_dark_mode(), standard_font ? standard_font : LV_FONT_DEFAULT);

#if USE_DESKTOP
    simulator_frame.bind_dark_mode(view_model.dark_mode_subject());
#endif

    hotspot::Engine engine;
    if (const char* demo = std::getenv("CARDSPOT_DEMO"); demo && demo[0] == '1') {
        engine.set_demo(true);
    }
    // P25: P25Hosts.json in the user directory, kept up to date from DVRef, plus the
    // private hosts file ("TG address port" lines), made with a short how-to the first time.
    hotspot::Engine::Paths paths;
    paths.ini = ini_path;
    paths.gateway_ini = (dir / "P25Gateway.ini").string();
    paths.dapnet_ini = (dir / "DAPNETGateway.ini").string();
    paths.id_file = id_file;
    paths.log_file = (dir / "hotspot.log").string();
    paths.p25.id_file = id_file;
    {
        const auto audio = assets.resolve("data/P25Audio");
        paths.p25.audio_dir = audio.empty() ? std::string() : audio.string();
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        // Downloaded from DVRef when P25 is on (see dvref_hosts.h); an empty list until then.
        const auto hosts = dir / "P25Hosts.json";
        if (!std::filesystem::exists(hosts, ec)) {
            std::ofstream(hosts) << "{\"reflectors\":[]}\n";
        }
        paths.p25.hosts_json = hosts.string();
        const auto private_hosts = dir / "P25HostsPrivate.txt";
        if (!std::filesystem::exists(private_hosts, ec)) {
            std::ofstream(private_hosts) << "# P25 reflectors you add by hand, one per line: talkgroup address port\n"
                                            "# for example:\n# 10200 p25.example.org 41000\n";
        }
        paths.p25.private_hosts = private_hosts.string();
        view_model.set_p25_host_files(paths.p25.hosts_json, paths.p25.private_hosts);
    }
    hotspot::Settings running_settings;   // what the hotspot was last started with
    auto start_hotspot = [&] {
        running_settings = view_model.settings();
        engine.start(running_settings, paths);
    };

    // Dim screen: the backlight dims after a while with no keys and no calls or pages, and comes back on either.
    platform::Backlight backlight;
    auto last_activity = std::chrono::steady_clock::now();
    auto wake_screen = [&] {
        last_activity = std::chrono::steady_clock::now();
        if (!backlight.dimmed()) return false;
        backlight.wake();
        return true;
    };

    ScreenManager screen_manager(view_model, assets);
    screen_manager.start();
    ShortcutController shortcuts(view_model, assets, [&] {
        std::string error;
        if (!hotspot::save_settings(settings_path, view_model.settings(), error)) {
            LOG_WARN("failed to save settings: {}", error);
        }
        wake_screen();
        hotspot::Engine::apply_live_settings(view_model.settings());
        // Only app settings changed (Dim screen, Normalise gain): no need to drop the network.
        if (engine.started() && hotspot::same_radio_settings(running_settings, view_model.settings())) return false;
        start_hotspot();
        return true;
    }, [&] {
        // M: swap DMR and P25, each on its own frequency, and restart the hotspot if it is running.
        auto settings = view_model.settings();
        const std::string mode = hotspot::swap_voice_mode(settings);
        view_model.set_settings(settings);
        std::string error;
        if (!hotspot::save_settings(settings_path, settings, error)) {
            LOG_WARN("failed to save settings: {}", error);
        }
        if (engine.started()) start_hotspot();
        const std::string problem = hotspot::validate(settings);
        if (!problem.empty()) {
            shortcuts.show(mode + ": " + problem, view::widgets::ToastTone::Warning, 3000);
        } else {
            shortcuts.show(mode + " on " + model::format_mhz(hotspot::active_radio(settings).rx_hz),
                                view::widgets::ToastTone::Success, 2200);
        }
    }, wake_screen);

    DarkModePersistence dark_mode_persistence{app_config_path, view_model.is_dark_mode(), config};
    auto* dark_mode_observer = lv_subject_add_observer(view_model.dark_mode_subject(),
                                                        persist_dark_mode_observer,
                                                        &dark_mode_persistence);

    bool running = true;
    auto* quit_observer = lv_subject_add_observer(view_model.quit_requested_subject(),
                                                  quit_requested_observer,
                                                  &running);

    // The hotspot runs while the app is open.
    start_hotspot();

    if (const char* page = std::getenv("CARDSPOT_PAGE")) {
        // For screenshots: log, info, settings, talkgroups (the P25 talkgroup list open) or greetz (F12).
        const std::string which = page;
        if (which == "log") view_model.show_page(model::AppPage::Log);
        else if (which == "info") view_model.show_page(model::AppPage::Info);
        else if (which == "settings" || which == "talkgroups") view_model.open_settings(hotspot::Engine::find_modems());
        if (which == "greetz") shortcuts.show_greetz();
        if (which == "talkgroups") {
            for (int i = 0; i < model::SettingsForm::RowCount &&
                            view_model.settings_selected_row() != model::SettingsForm::P25Talkgroup; ++i) {
                view_model.settings_select(1);
            }
            view_model.settings_begin_edit();
        }
    }

    uint64_t shown_revision = ~0ULL;
    std::chrono::system_clock::time_point last_heard{};
    auto last_refresh = std::chrono::steady_clock::now();
    // CARDSPOT_SNAPSHOT=<seconds>: save a screenshot after that long and quit (for the README's pictures).
    const char* snapshot_env = std::getenv("CARDSPOT_SNAPSHOT");
    const bool snapshot = snapshot_env != nullptr;
    const int snapshot_seconds = snapshot ? std::max(1, std::atoi(snapshot_env)) : 0;
    const auto started_at = std::chrono::steady_clock::now();

    LOG_INFO("LVGL app started at {}x{}", lv_display_get_horizontal_resolution(display),
             lv_display_get_vertical_resolution(display));
    std::signal(SIGTERM, on_stop_signal);
    std::signal(SIGINT, on_stop_signal);
    std::signal(SIGHUP, on_stop_signal);
    while (running && !g_stop_signal
#if USE_DESKTOP
           && simulator_frame.process_events()
#endif
    ) {
        engine.poll();

        if (view_model.take_toggle_request()) {
            if (engine.started()) {
                engine.stop();
                shortcuts.show("Hotspot stopped");
            } else {
                start_hotspot();
                shortcuts.show(engine.started() ? "Hotspot starting" : "Finish the settings first (8)",
                               engine.started() ? view::widgets::ToastTone::Default : view::widgets::ToastTone::Warning);
            }
            shown_revision = ~0ULL;
        }

        const auto now = std::chrono::steady_clock::now();
        {
            // A call in progress, or a new call or page in the list, wakes the screen and keeps it awake.
            const auto& status = engine.status();
            bool in_call = false;   // a kerchunk (a network call under 2 s) doesn't count
            for (int slot = 0; slot < 3; ++slot) {
                if (status.active[slot] && hotspot::call_shown(status.calls[slot])) in_call = true;
            }
            const auto newest = status.heard.empty() ? std::chrono::system_clock::time_point{} : status.heard.front().ended;
            if (in_call || newest != last_heard) {
                last_heard = newest;
                wake_screen();
            }
            const int dim_after = view_model.settings().dim_screen_s;
            if (dim_after > 0 && !backlight.dimmed() && now - last_activity >= std::chrono::seconds(dim_after)) {
                backlight.dim();
            } else if (dim_after == 0 && backlight.dimmed()) {
                backlight.wake();
            }
        }
        if (engine.status().revision != shown_revision || now - last_refresh >= std::chrono::seconds(1)) {
            view_model.update_status(engine.status(), engine.started());
            shown_revision = engine.status().revision;
            last_refresh = now;
        }

        // Sleep until LVGL's next timer is due (at most 10 ms, so keys and the engine stay quick). lv_delay_ms
        // would spin on the device, where no delay callback is set, keeping a core at 100%.
        const uint32_t next_ms = lv_timer_handler();
        std::this_thread::sleep_for(std::chrono::milliseconds(std::clamp<uint32_t>(next_ms, 1U, 10U)));

        if (snapshot && now - started_at >= std::chrono::seconds(snapshot_seconds)) {
            const auto result = platform::screenshot::capture_active_screen();
            LOG_WARN("snapshot: {}", result.success ? result.path : result.error);
            running = false;
        }
    }

    engine.stop();

    if (quit_observer) {
        lv_observer_remove(quit_observer);
    }
    if (dark_mode_observer) {
        lv_observer_remove(dark_mode_observer);
    }

    return 0;
}

} // namespace app
