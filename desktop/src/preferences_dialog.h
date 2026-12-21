/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "hotspot/hotspot_settings.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSlider;
class QSpinBox;
class QTabWidget;

namespace desktop {

// Preferences: every setting the Cardputer's Settings page has, on tabs. Works on a copy: settings() is the result
// once the dialog is accepted.
class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    PreferencesDialog(const hotspot::Settings& settings, const QString& p25_hosts_json, const QString& p25_private_hosts,
                      QWidget* parent = nullptr);

    hotspot::Settings settings() const;

private:
    QWidget* build_station();
    QWidget* build_dmr();
    QWidget* build_p25();
    QWidget* build_pocsag();
    QWidget* build_modem();
    void load(const hotspot::Settings& s);
    void refresh_modems(const QString& keep);
    QString current_modem() const;
    void update_enabled();
    void update_problem();

    hotspot::Settings original_;
    QString p25_hosts_json_;
    QString p25_private_hosts_;
    QTabWidget* tabs_{nullptr};
    QLabel* problem_{nullptr};

    // Station
    QLineEdit* callsign_{nullptr};
    QLineEdit* dmr_id_{nullptr};
    QSpinBox* essid_{nullptr};
    QDoubleSpinBox* rx_freq_{nullptr};
    QDoubleSpinBox* tx_freq_{nullptr};
    QCheckBox* duplex_{nullptr};
    // DMR
    QCheckBox* dmr_enabled_{nullptr};
    QComboBox* network_{nullptr};
    QLineEdit* server_{nullptr};
    QSpinBox* port_{nullptr};
    QLineEdit* password_{nullptr};
    QLineEdit* options_{nullptr};
    QSpinBox* colour_code_{nullptr};
    QCheckBox* normalise_gain_{nullptr};
    // P25
    QCheckBox* p25_enabled_{nullptr};
    QLineEdit* p25_nac_{nullptr};
    QComboBox* p25_talkgroup_{nullptr};
    QCheckBox* p25_own_freq_{nullptr};
    QDoubleSpinBox* p25_rx_freq_{nullptr};
    QDoubleSpinBox* p25_tx_freq_{nullptr};
    QSpinBox* p25_rx_offset_{nullptr};
    QSpinBox* p25_tx_offset_{nullptr};
    // POCSAG
    QCheckBox* pocsag_enabled_{nullptr};
    QDoubleSpinBox* pocsag_freq_{nullptr};
    QLineEdit* dapnet_key_{nullptr};
    QLineEdit* dapnet_server_{nullptr};
    QSpinBox* dapnet_port_{nullptr};
    // Modem
    QComboBox* modem_{nullptr};
    QSpinBox* rx_offset_{nullptr};
    QSpinBox* tx_offset_{nullptr};
    QSlider* tx_level_{nullptr};
    QLabel* tx_level_value_{nullptr};
    QComboBox* oled_rotate_{nullptr};
};

} // namespace desktop
