/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "hotspot/hotspot_engine.h"
#include "hotspot/hotspot_settings.h"

#include <QMainWindow>

#include <chrono>
#include <string>

class QAction;
class QLabel;
class QPlainTextEdit;
class QTabWidget;
class QTableView;
class QTimer;

namespace desktop {

class HeardModel;
class NowPanel;
class StatusLight;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(bool demo, QWidget* parent = nullptr);
    ~MainWindow() override;

    // For screenshots: "log", "pages" or "preferences".
    void show_page(const QString& page);

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void build_actions();
    void build_menus();
    void build_toolbar();
    void build_central();
    void build_status_bar();

    void start_hotspot();
    void toggle_hotspot();
    void switch_mode();
    void set_mode(bool p25);
    void mode_changed(const std::string& mode);
    void open_preferences();
    void save_settings();
    void about();

    void poll();
    void refresh(bool full);
    void refresh_lights();
    void refresh_now();
    void refresh_info();
    void take_heard();
    void take_log();

    QString dir_path(const char* name) const;

    hotspot::Engine engine_;
    hotspot::Engine::Paths paths_;
    hotspot::Settings settings_;
    hotspot::Settings running_settings_;
    QString dir_;

    QTimer* timer_{nullptr};
    uint64_t shown_revision_{~0ULL};
    std::chrono::steady_clock::time_point last_refresh_{};
    std::chrono::system_clock::time_point last_heard_{};
    std::string last_log_line_;
    size_t last_log_size_{0};

    QAction* start_action_{nullptr};
    QAction* mode_action_{nullptr};
    QAction* dmr_action_{nullptr};
    QAction* p25_action_{nullptr};
    QAction* preferences_action_{nullptr};
    QAction* quit_action_{nullptr};
    QAction* clear_action_{nullptr};

    NowPanel* now_{nullptr};
    QLabel* info_[7]{};
    QTabWidget* tabs_{nullptr};
    HeardModel* heard_{nullptr};
    HeardModel* pages_{nullptr};
    QTableView* heard_view_{nullptr};
    QTableView* pages_view_{nullptr};
    QPlainTextEdit* log_{nullptr};

    StatusLight* modem_light_{nullptr};
    StatusLight* net_light_{nullptr};
    StatusLight* p25_light_{nullptr};
    StatusLight* dapnet_light_{nullptr};
};

} // namespace desktop
