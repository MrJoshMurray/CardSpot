/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "now_panel.h"

#include "heard_model.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>

#include <chrono>

namespace desktop {
namespace {

const QColor kNetwork(0x2f, 0x8f, 0xe0);   // blue, as on the Cardputer
const QColor kRadio(0x22, 0xb5, 0x73);     // green
const QColor kWarning(0xe0, 0xa0, 0x20);   // amber

QString clock_text(int seconds) {
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

} // namespace

NowPanel::NowPanel(QWidget* parent) : QFrame(parent) {
    setFrameShape(QFrame::StyledPanel);
    setAutoFillBackground(true);
    setBackgroundRole(QPalette::Base);
    setMinimumHeight(84);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    callsign_ = new QLabel(this);
    QFont big = callsign_->font();
    big.setPointSizeF(big.pointSizeF() * 1.9);
    big.setBold(true);
    callsign_->setFont(big);
    callsign_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    // The caller's first name from the ID file, beside the callsign.
    name_ = new QLabel(this);
    QFont name_font = name_->font();
    name_font.setPointSizeF(name_font.pointSizeF() * 1.6);
    name_->setFont(name_font);
    name_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    flag_ = new QLabel(this);
    country_ = new QLabel(this);
    QFont medium = country_->font();
    medium.setPointSizeF(medium.pointSizeF() * 1.25);
    country_->setFont(medium);
    country_->setForegroundRole(QPalette::PlaceholderText);

    timer_ = new QLabel(this);
    QFont digits = big;   // the app's font: Arial's digits are all the same width, so the timer doesn't jiggle
    digits.setBold(false);
    digits.setPointSizeF(big.pointSizeF() * 0.85);
    timer_->setFont(digits);
    timer_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    detail_ = new QLabel(this);
    detail_->setForegroundRole(QPalette::PlaceholderText);
    detail_->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* top = new QHBoxLayout;
    top->setSpacing(10);
    top->addWidget(callsign_);
    top->addWidget(name_);
    top->addSpacing(6);
    top->addWidget(flag_);
    top->addWidget(country_);
    top->addStretch(1);
    top->addWidget(timer_);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 10, 16, 10);
    layout->setSpacing(2);
    layout->addLayout(top);
    layout->addWidget(detail_);

    show_call(nullptr, tr("Hotspot stopped"), {}, false);
}

void NowPanel::show_call(const hotspot::Call* call, const QString& idle_title, const QString& idle_detail, bool warning) {
    if (!call) {
        callsign_->setText(idle_title);
        callsign_->setForegroundRole(QPalette::PlaceholderText);
        name_->clear();
        flag_->clear();
        flag_->hide();
        country_->clear();
        timer_->clear();
        detail_->setText(idle_detail);
        accent_ = warning ? kWarning : QColor();
        update();
        return;
    }

    callsign_->setText(QString::fromStdString(call->src));
    callsign_->setForegroundRole(QPalette::WindowText);
    name_->setText(QString::fromStdString(call->name));
    const QIcon flag = flag_icon(call->src);
    if (flag.isNull()) {
        flag_->hide();
    } else {
        // The flags are 16 x 12; shown at twice that, which still looks crisp enough at this size.
        flag_->setPixmap(flag.pixmap(QSize(16, 12)).scaled(QSize(32, 24), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        flag_->show();
    }
    country_->setText(country_name(call->src));

    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - call->started);
    timer_->setText(clock_text(static_cast<int>(elapsed.count())));

    QStringList parts{call_target(*call), call_slot(*call), call->network ? tr("Network") : tr("Your radio")};
    if (!call->network && call->ber > 0.0f) parts << tr("BER %1%").arg(call->ber, 0, 'f', 1);
    if (call->src_id) parts << tr("DMR ID %1").arg(call->src_id);
    detail_->setText(parts.join(QStringLiteral("  \u00b7  ")));
    accent_ = call->network ? kNetwork : kRadio;
    update();
}

void NowPanel::paintEvent(QPaintEvent* event) {
    QFrame::paintEvent(event);
    if (!accent_.isValid()) return;
    // A coloured bar down the left edge: green for your radio, blue for the network, amber for a problem.
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent_);
    painter.drawRoundedRect(QRectF(6, 8, 5, height() - 16), 2.5, 2.5);
}

} // namespace desktop
