/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "hotspot/hotspot_engine.h"

#include <QFrame>

class QLabel;

namespace desktop {

// The "On air" panel at the top of the window: the call in progress (callsign, flag and country, talkgroup, slot,
// where it came from and how long it has run), or what the hotspot is doing when nobody is talking.
class NowPanel : public QFrame {
    Q_OBJECT
public:
    explicit NowPanel(QWidget* parent = nullptr);

    // Shows the call in progress, if there is one; otherwise `idle_title` and `idle_detail`. `warning` marks the
    // idle text as a problem (amber).
    void show_call(const hotspot::Call* call, const QString& idle_title, const QString& idle_detail, bool warning);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QLabel* callsign_;
    QLabel* name_;
    QLabel* flag_;
    QLabel* country_;
    QLabel* timer_;
    QLabel* detail_;
    QColor accent_;
};

} // namespace desktop
