/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "app_paths.h"
#ifdef CARDSPOT_BLUETOOTH
#include "ble_modem.h"
#endif
#include "mac_activity.h"
#include "main_window.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFont>
#include <QIcon>
#include <QLockFile>
#include <QMessageBox>
#include <QScreen>
#include <QTimer>

#include <algorithm>
#include <csignal>

namespace {

void on_stop_signal(int) {
    // Leave the event loop, so the hotspot stops cleanly (as a window close would).
    QMetaObject::invokeMethod(qApp, &QCoreApplication::quit, Qt::QueuedConnection);
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("CardSpot"));
    QApplication::setOrganizationName(QStringLiteral("CardSpot"));
    QApplication::setApplicationVersion(QStringLiteral(CARDSPOT_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("cardspot-desktop"));
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/cardspot.png")));
#ifdef CARDSPOT_BLUETOOTH
    ble::register_port();   // "ble:..." modem settings: the bridge over Bluetooth LE
#endif

    // A classic sans serif rather than the desktop's own: Helvetica on a Mac, Arial (or Liberation Sans, which has
    // the same shapes and widths) on Linux. The desktop's size is kept.
    {
        QFont font = QApplication::font();
        font.setFamilies({QStringLiteral("Helvetica Neue"), QStringLiteral("Helvetica"), QStringLiteral("Arial"),
                          QStringLiteral("Liberation Sans"), QStringLiteral("Nimbus Sans"), QStringLiteral("DejaVu Sans")});
#if !defined(Q_OS_MACOS)
        font.setFamilies({QStringLiteral("Arial"), QStringLiteral("Liberation Sans"), QStringLiteral("Helvetica"),
                          QStringLiteral("Nimbus Sans"), QStringLiteral("DejaVu Sans")});
#endif
        QApplication::setFont(font);
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("CardSpot: a DMR, P25 and POCSAG hotspot for an MMDVM modem."));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption demo(QStringLiteral("demo"), QStringLiteral("Show invented activity instead of running the hotspot."));
    QCommandLineOption page(QStringLiteral("page"), QStringLiteral("Open on a page: log, pages or preferences."),
                            QStringLiteral("page"));
    QCommandLineOption snapshot(QStringLiteral("snapshot"),
                                QStringLiteral("Save a screenshot of the window to <file> after a few seconds, then quit."),
                                QStringLiteral("file"));
    QCommandLineOption snapshot_after(QStringLiteral("snapshot-after"), QStringLiteral("Seconds to wait before the screenshot (6)."),
                                      QStringLiteral("seconds"), QStringLiteral("6"));
    parser.addOptions({demo, page, snapshot, snapshot_after});
    parser.process(app);

    // One hotspot per computer: the radio code it runs is not made to run twice in one process, and two copies
    // would fight over the modem.
    QDir().mkpath(desktop::config_dir());
    QLockFile lock(QDir(desktop::config_dir()).filePath(QStringLiteral("cardspot.lock")));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(100)) {
        QMessageBox::information(nullptr, QStringLiteral("CardSpot"), QObject::tr("CardSpot is already running."));
        return 1;
    }

    desktop::MainWindow window(parser.isSet(demo) || qEnvironmentVariableIntValue("CARDSPOT_DEMO") == 1);
    window.show();
    desktop::keep_running_in_background();   // macOS: no App Nap, or the modem's audio breaks up
    if (parser.isSet(page)) window.show_page(parser.value(page));

    if (parser.isSet(snapshot)) {
        const QString file = parser.value(snapshot);
        const int delay_ms = std::max(1, parser.value(snapshot_after).toInt()) * 1000;
        QTimer::singleShot(delay_ms, &app, [&window, file] {
            QWidget* target = QApplication::activeModalWidget() ? QApplication::activeModalWidget() : &window;
            target->grab().save(file);
            QApplication::closeAllWindows();
            QCoreApplication::quit();
        });
    }

    std::signal(SIGINT, on_stop_signal);
    std::signal(SIGTERM, on_stop_signal);
    const int result = QApplication::exec();
    return result;
}
