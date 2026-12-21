/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "heard_model.h"

#include "callsign_country.h"

#include <QFont>
#include <QHash>
#include <QIcon>
#include <QLocale>

namespace desktop {

QIcon flag_icon(const std::string& callsign) {
    static QHash<QString, QIcon> cache;
    const auto country = model::callsign_country(callsign);
    if (!country.flag) return {};
    const QString code = QString::fromLatin1(country.flag);
    auto it = cache.find(code);
    if (it == cache.end()) it = cache.insert(code, QIcon(QStringLiteral(":/flags/%1.png").arg(code)));
    return *it;
}

QString country_name(const std::string& callsign) {
    const auto country = model::callsign_country(callsign);
    return country.name ? QString::fromUtf8(country.name) : QString();
}

QString call_target(const hotspot::Call& call) {
    return QStringLiteral("%1 %2").arg(call.group ? QStringLiteral("TG") : QStringLiteral("PC")).arg(call.dst_id);
}

QString call_slot(const hotspot::Call& call) {
    return call.p25 ? QStringLiteral("P25") : QStringLiteral("TS%1").arg(call.slot);
}

HeardModel::HeardModel(Kind kind, QObject* parent) : QAbstractTableModel(parent), kind_(kind) {}

void HeardModel::add(const hotspot::Call& call) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(call.ended.time_since_epoch()).count();
    beginInsertRows({}, 0, 0);
    rows_.prepend({QDateTime::fromMSecsSinceEpoch(ms), call});
    endInsertRows();
    if (rows_.size() > kMaxRows) {
        beginRemoveRows({}, kMaxRows, static_cast<int>(rows_.size()) - 1);
        rows_.resize(kMaxRows);
        endRemoveRows();
    }
}

void HeardModel::clear() {
    beginResetModel();
    rows_.clear();
    endResetModel();
}

int HeardModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

int HeardModel::columnCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return kind_ == Kind::Calls ? int(CallColumnCount) : int(PageColumnCount);
}

QVariant HeardModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= rows_.size()) return {};
    const auto& row = rows_[index.row()];
    const auto& call = row.call;
    const int column = index.column();

    if (kind_ == Kind::Pages) {
        if (role == Qt::DisplayRole) {
            switch (column) {
                case PageTime: return QLocale().toString(row.ended.time(), QStringLiteral("HH:mm:ss"));
                case Ric: return QString::number(call.dst_id);
                case Message: return QString::fromStdString(call.text);
                default: break;
            }
        } else if (role == Qt::ToolTipRole) {
            if (column == PageTime) return QLocale().toString(row.ended, QStringLiteral("dd-MMM-yyyy HH:mm:ss"));
            if (column == Message) return QString::fromStdString(call.text);
        } else if (role == Qt::TextAlignmentRole && column == Ric) {
            return QVariant(Qt::AlignRight | Qt::AlignVCenter);
        }
        return {};
    }

    switch (role) {
        case Qt::DisplayRole:
            switch (column) {
                case Time: return QLocale().toString(row.ended.time(), QStringLiteral("HH:mm:ss"));
                case Callsign: return QString::fromStdString(call.src);
                case Name: return QString::fromStdString(call.name);
                case Country: return country_name(call.src);
                case Target: return call_target(call);
                case Slot: return call_slot(call);
                case Source: return call.network ? tr("Network") : tr("RF");
                case Duration: return QStringLiteral("%1 s").arg(call.duration_s, 0, 'f', 1);
                case Ber: return call.network ? QString() : QStringLiteral("%1%").arg(call.ber, 0, 'f', 1);
                case Loss: return call.network ? QStringLiteral("%1%").arg(call.loss, 0, 'f', 0) : QString();
                default: break;
            }
            break;
        case Qt::DecorationRole:
            if (column == Callsign) return flag_icon(call.src);
            break;
        case Qt::FontRole:
            if (column == Callsign) {
                QFont font;
                font.setBold(true);
                return font;
            }
            break;
        case Qt::ToolTipRole:
            if (column == Time) return QLocale().toString(row.ended, QStringLiteral("dd-MMM-yyyy HH:mm:ss"));
            if (column == Callsign && call.src_id) return tr("DMR ID %1").arg(call.src_id);
            break;
        case Qt::TextAlignmentRole:
            if (column == Duration || column == Ber || column == Loss) return QVariant(Qt::AlignRight | Qt::AlignVCenter);
            break;
        case Qt::UserRole:   // for sorting
            switch (column) {
                case Time: return row.ended;
                case Duration: return call.duration_s;
                case Ber: return call.ber;
                case Loss: return call.loss;
                default: return data(index, Qt::DisplayRole);
            }
        default:
            break;
    }
    return {};
}

QVariant HeardModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
    if (kind_ == Kind::Pages) {
        static const char* const kTitles[PageColumnCount] = {QT_TR_NOOP("Time"), QT_TR_NOOP("RIC"), QT_TR_NOOP("Message")};
        return section < PageColumnCount ? tr(kTitles[section]) : QVariant();
    }
    static const char* const kTitles[CallColumnCount] = {
        QT_TR_NOOP("Time"), QT_TR_NOOP("Callsign"), QT_TR_NOOP("Name"), QT_TR_NOOP("Country"), QT_TR_NOOP("Target"),
        QT_TR_NOOP("Slot"), QT_TR_NOOP("Source"), QT_TR_NOOP("Duration"), QT_TR_NOOP("BER"), QT_TR_NOOP("Loss")};
    return section < CallColumnCount ? tr(kTitles[section]) : QVariant();
}

} // namespace desktop
