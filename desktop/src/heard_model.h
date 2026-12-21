/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "hotspot/hotspot_engine.h"

#include <QAbstractTableModel>
#include <QDateTime>
#include <QVector>

namespace desktop {

// The calls (or, for the Pages tab, the DAPNET pages) the hotspot has handled, newest first. The engine only keeps
// the last 20; this keeps up to kMaxRows for the session.
class HeardModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum class Kind { Calls, Pages };
    enum CallColumn { Time, Callsign, Name, Country, Target, Slot, Source, Duration, Ber, Loss, CallColumnCount };
    enum PageColumn { PageTime, Ric, Message, PageColumnCount };
    static constexpr int kMaxRows = 1000;

    explicit HeardModel(Kind kind, QObject* parent = nullptr);

    // Adds a finished call or page (the caller picks which go to which model).
    void add(const hotspot::Call& call);
    void clear();

    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    struct Row {
        QDateTime ended;
        hotspot::Call call;
    };
    Kind kind_;
    QVector<Row> rows_;
};

// A flag icon for a callsign ("" if none), from the images built into the app.
QIcon flag_icon(const std::string& callsign);
// "Scotland", "USA", ... or "".
QString country_name(const std::string& callsign);
// "TG 91", "PC 2345678"
QString call_target(const hotspot::Call& call);
// "TS2", "P25"
QString call_slot(const hotspot::Call& call);

} // namespace desktop
