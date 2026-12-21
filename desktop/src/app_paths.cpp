/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "app_paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace desktop {

QString config_dir() {
#if defined(Q_OS_MACOS)
    // ~/Library/Application Support/CardSpot
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(base).filePath(QStringLiteral("CardSpot"));
#else
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty() || !QDir::isAbsolutePath(base)) base = QDir::home().filePath(QStringLiteral(".config"));
    return QDir(base).filePath(QStringLiteral("cardspot"));
#endif
}

QString asset_path(const QString& relative) {
    const QString app = QCoreApplication::applicationDirPath();
    const QStringList roots = {
#if defined(Q_OS_MACOS)
        QDir(app).filePath(QStringLiteral("../Resources")),   // inside CardSpot.app
#endif
        QDir(app).filePath(QStringLiteral("../share/cardspot")),
        QStringLiteral(CARDSPOT_INSTALL_DATADIR),
        QStringLiteral("/usr/share/cardspot"),
        QStringLiteral(CARDSPOT_SOURCE_ASSETS),
    };
    for (const auto& root : roots) {
        const QFileInfo info(QDir(root).filePath(relative));
        if (info.exists()) return info.absoluteFilePath();
    }
    return {};
}

} // namespace desktop
