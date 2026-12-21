/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "status_light.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>

namespace desktop {

class StatusLight::Dot : public QWidget {
public:
    explicit Dot(QWidget* parent) : QWidget(parent) { setFixedSize(12, 12); }
    void set_colour(const QColor& colour) {
        colour_ = colour;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(colour_.darker(140), 1));
        painter.setBrush(colour_);
        painter.drawEllipse(QRectF(1.5, 1.5, 9, 9));
    }

private:
    QColor colour_{0x8a, 0x8a, 0x8a};
};

StatusLight::StatusLight(const QString& name, QWidget* parent) : QWidget(parent), name_(name) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 0, 6, 0);
    layout->setSpacing(5);
    dot_ = new Dot(this);
    label_ = new QLabel(name, this);
    layout->addWidget(dot_);
    layout->addWidget(label_);
}

void StatusLight::set(State state, const QString& text, const QString& tooltip) {
    QColor colour(0x8a, 0x8a, 0x8a);
    switch (state) {
        case State::Busy: colour = QColor(0xe0, 0xa0, 0x20); break;
        case State::Good: colour = QColor(0x22, 0xb5, 0x73); break;
        case State::Bad: colour = QColor(0xe0, 0x50, 0x50); break;
        case State::Off: break;
    }
    dot_->set_colour(colour);
    label_->setText(text.isEmpty() ? name_ : name_ + QStringLiteral(": ") + text);
    setToolTip(tooltip);
}

} // namespace desktop
