/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QWidget>

class QLabel;

namespace desktop {

// A status bar item: a small coloured light and a word, e.g. "● Network: Logged in".
class StatusLight : public QWidget {
    Q_OBJECT
public:
    enum class State { Off, Busy, Good, Bad };

    explicit StatusLight(const QString& name, QWidget* parent = nullptr);

    void set(State state, const QString& text, const QString& tooltip = {});

private:
    class Dot;
    Dot* dot_;
    QLabel* label_;
    QString name_;
};

} // namespace desktop
