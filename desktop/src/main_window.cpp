/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "main_window.h"

#ifdef CARDSPOT_BLUETOOTH
#include "ble_modem.h"
#endif

#include "app_paths.h"
#include "heard_model.h"
#include "mac_window.h"
#include "now_panel.h"
#include "preferences_dialog.h"
#include "settings_form.h"
#include "status_light.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QEvent>
#include <QMouseEvent>
#include <QFile>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenuBar>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTableView>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace desktop {
namespace {

const char* const kProjectUrl = "https://github.com/MrJoshMurray/CardSpot";

enum InfoRow { InfoModem, InfoFirmware, InfoLogin, InfoFrequency, InfoDmr, InfoP25, InfoDapnet, InfoRowCount };

QIcon themed_icon(const char* name, QStyle::StandardPixmap fallback, const QWidget* widget) {
    return QIcon::fromTheme(QString::fromLatin1(name), widget->style()->standardIcon(fallback));
}

// Start and stop, drawn here for macOS and for desktops with no icon theme. The style's own media
// icons there are outlines that look like an empty check box.
QIcon media_icon(bool stop) {
    const char* name = stop ? "media-playback-stop" : "media-playback-start";
#if !defined(Q_OS_MACOS)   // Qt 6.7+ on macOS maps theme names to SF Symbols, whose stop is the same outline
    if (QIcon::hasThemeIcon(QString::fromLatin1(name))) return QIcon::fromTheme(QString::fromLatin1(name));
#else
    Q_UNUSED(name);
#endif
    QIcon icon;
    for (int size : {16, 22, 32, 44, 64}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(stop ? QColor(0xC0, 0x39, 0x2B) : QColor(0x1E, 0x9E, 0x5A));   // red stop, green start
        const qreal m = size * 0.2;
        if (stop) {
            painter.drawRoundedRect(QRectF(m, m, size - 2 * m, size - 2 * m), size * 0.08, size * 0.08);
        } else {
            QPolygonF triangle;
            triangle << QPointF(m * 1.2, m) << QPointF(size - m, size / 2.0) << QPointF(m * 1.2, size - m);
            painter.drawPolygon(triangle);
        }
        icon.addPixmap(pixmap);
    }
    return icon;
}

// An icon from the desktop's theme, or none (macOS has no icon theme, and its menus and toolbars are usually text).
QIcon themed_icon(const char* name) { return QIcon::fromTheme(QString::fromLatin1(name)); }

QString mhz(uint32_t hz) { return QString::fromStdString(model::format_mhz(hz)); }

// "Cannot open the modem: no such file" -> {"Cannot open the modem", "No such file"}
std::pair<QString, QString> split_problem(const std::string& problem) {
    const QString text = QString::fromStdString(problem);
    const int at = text.indexOf(QStringLiteral(": "));
    if (at < 0) return {text, {}};
    QString detail = text.mid(at + 2);
    if (!detail.isEmpty()) detail[0] = detail[0].toUpper();
    return {text.left(at), detail};
}

QString port_label(const std::string& path) {
#ifdef CARDSPOT_BLUETOOTH
    const QString bluetooth = ble::id_from_setting(QString::fromStdString(path));
    if (!bluetooth.isEmpty()) {
        const QString known = ble::device_name(bluetooth);
        return MainWindow::tr("Bluetooth: %1").arg(known.isEmpty() ? bluetooth : known);
    }
#endif
    QString name = QString::fromStdString(path).section(QLatin1Char('/'), -1);
    if (name.startsWith(QLatin1String("usb-"))) name = name.mid(4);
    if (path.find("/by-id/") != std::string::npos && name.contains(QLatin1Char('_'))) name = name.section(QLatin1Char('_'), 0, 0);
    return name;
}

QTableView* make_table(QAbstractItemModel* model, QWidget* parent) {
    auto* proxy = new QSortFilterProxyModel(parent);
    proxy->setSourceModel(model);
    proxy->setSortRole(Qt::UserRole);
    auto* view = new QTableView(parent);
    view->setModel(proxy);
    view->setSortingEnabled(true);
    view->sortByColumn(-1, Qt::AscendingOrder);   // newest first, as added, until a header is clicked
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setAlternatingRowColors(true);
    view->setShowGrid(false);
    view->setWordWrap(false);
    view->verticalHeader()->hide();
    view->verticalHeader()->setDefaultSectionSize(view->fontMetrics().height() + 8);
    view->horizontalHeader()->setHighlightSections(false);
    view->horizontalHeader()->setStretchLastSection(true);
    view->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return view;
}

} // namespace

MainWindow::MainWindow(bool demo, QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("CardSpot"));
    setWindowIcon(QIcon(QStringLiteral(":/cardspot.png")));
    setUnifiedTitleAndToolBarOnMac(true);

    // Files: the same layout as on the Cardputer, so settings.conf can be copied between them.
    dir_ = config_dir();
    QDir().mkpath(dir_);
    std::string error;
    if (!hotspot::load_settings(dir_path("settings.conf").toStdString(), settings_, error)) {
        // No settings yet: the defaults, until Preferences are saved.
    }
    paths_.ini = dir_path("MMDVM-Host.ini").toStdString();
    paths_.gateway_ini = dir_path("P25Gateway.ini").toStdString();
    paths_.dapnet_ini = dir_path("DAPNETGateway.ini").toStdString();
    paths_.log_file = dir_path("hotspot.log").toStdString();
    paths_.id_file = dir_path("DMRIds.dat").toStdString();
    paths_.p25.id_file = paths_.id_file;
    paths_.p25.audio_dir = asset_path(QStringLiteral("data/P25Audio")).toStdString();
    paths_.p25.hosts_json = dir_path("P25Hosts.json").toStdString();
    paths_.p25.private_hosts = dir_path("P25HostsPrivate.txt").toStdString();
    {
        // The DMR ID list starts as the copy installed with the app; the hotspot keeps it up to date from there.
        if (!QFile::exists(QString::fromStdString(paths_.id_file))) {
            const QString bundled = asset_path(QStringLiteral("data/DMRIds.dat"));
            if (!bundled.isEmpty()) QFile::copy(bundled, QString::fromStdString(paths_.id_file));
        }
        std::error_code ec;
        if (!std::filesystem::exists(paths_.p25.hosts_json, ec)) std::ofstream(paths_.p25.hosts_json) << "{\"reflectors\":[]}\n";
        if (!std::filesystem::exists(paths_.p25.private_hosts, ec)) {
            std::ofstream(paths_.p25.private_hosts) << "# P25 reflectors you add by hand, one per line: talkgroup address port\n"
                                                       "# for example:\n# 10200 p25.example.org 41000\n";
        }
    }
    engine_.set_demo(demo);

    build_actions();
    build_menus();
    build_toolbar();
    build_central();
    build_status_bar();

    QSettings window_state;
    if (!restoreGeometry(window_state.value(QStringLiteral("window/geometry")).toByteArray())) resize(1100, 640);
    restoreState(window_state.value(QStringLiteral("window/state")).toByteArray());

    timer_ = new QTimer(this);
    timer_->setInterval(50);
    connect(timer_, &QTimer::timeout, this, &MainWindow::poll);
    timer_->start();

    // The hotspot runs while the app is open, as on the Cardputer.
    start_hotspot();
    refresh(true);
}

MainWindow::~MainWindow() = default;

QString MainWindow::dir_path(const char* name) const { return QDir(dir_).filePath(QString::fromLatin1(name)); }

void MainWindow::build_actions() {
    start_action_ = new QAction(this);
    start_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_R));
    connect(start_action_, &QAction::triggered, this, &MainWindow::toggle_hotspot);

    mode_action_ = new QAction(this);
#if defined(Q_OS_MACOS)
    mode_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));   // Cmd+M is Minimise on a Mac
#else
    mode_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_M));
#endif
    connect(mode_action_, &QAction::triggered, this, &MainWindow::switch_mode);

    // The toolbar's DMR | P25 pair: the mode on air shows pressed in (both, when they share a frequency).
    dmr_action_ = new QAction(QStringLiteral("DMR"), this);
    p25_action_ = new QAction(QStringLiteral("P25"), this);
    dmr_action_->setCheckable(true);
    p25_action_->setCheckable(true);
    dmr_action_->setToolTip(tr("Put DMR on air"));
    p25_action_->setToolTip(tr("Put P25 on air"));
    connect(dmr_action_, &QAction::triggered, this, [this] { set_mode(false); });
    connect(p25_action_, &QAction::triggered, this, [this] { set_mode(true); });

    preferences_action_ = new QAction(tr("&Preferences\u2026"), this);
    preferences_action_->setShortcut(QKeySequence::Preferences);
    if (preferences_action_->shortcut().isEmpty()) preferences_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    preferences_action_->setMenuRole(QAction::PreferencesRole);
    preferences_action_->setIcon(themed_icon("configure"));
    connect(preferences_action_, &QAction::triggered, this, &MainWindow::open_preferences);

    quit_action_ = new QAction(tr("&Quit"), this);
    quit_action_->setShortcut(QKeySequence::Quit);
    if (quit_action_->shortcut().isEmpty()) quit_action_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    quit_action_->setMenuRole(QAction::QuitRole);
    quit_action_->setIcon(themed_icon("application-exit", QStyle::SP_DialogCloseButton, this));
    connect(quit_action_, &QAction::triggered, this, &QWidget::close);

    clear_action_ = new QAction(tr("&Clear Last Heard"), this);
    clear_action_->setIcon(themed_icon("edit-clear-history", QStyle::SP_DialogResetButton, this));
}

void MainWindow::build_menus() {
    auto* file = menuBar()->addMenu(tr("&File"));
    auto* open_folder = file->addAction(tr("Open &Settings Folder"));
    open_folder->setIcon(themed_icon("folder-open", QStyle::SP_DirOpenIcon, this));
    connect(open_folder, &QAction::triggered, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(dir_)); });
    auto* open_log = file->addAction(tr("Open &Log File"));
    connect(open_log, &QAction::triggered, this,
            [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(paths_.log_file))); });
    file->addSeparator();
    file->addAction(quit_action_);

    auto* edit = menuBar()->addMenu(tr("&Edit"));
    auto* copy_log = edit->addAction(tr("&Copy Log"));
    copy_log->setIcon(themed_icon("edit-copy", QStyle::SP_FileIcon, this));
    connect(copy_log, &QAction::triggered, this, [this] { QApplication::clipboard()->setText(log_->toPlainText()); });
    edit->addAction(clear_action_);
    edit->addSeparator();
    edit->addAction(preferences_action_);

    auto* hotspot_menu = menuBar()->addMenu(tr("&Hotspot"));
    hotspot_menu->addAction(start_action_);
    hotspot_menu->addAction(mode_action_);

    auto* view = menuBar()->addMenu(tr("&View"));
    const char* const pages[] = {QT_TR_NOOP("&Last Heard"), QT_TR_NOOP("&Pages"), QT_TR_NOOP("L&og")};
    for (int i = 0; i < 3; ++i) {
        auto* action = view->addAction(tr(pages[i]));
        action->setShortcut(QKeySequence(Qt::CTRL | (Qt::Key_1 + i)));
        connect(action, &QAction::triggered, this, [this, i] { tabs_->setCurrentIndex(i); });
    }
    view->addSeparator();
    view->setObjectName(QStringLiteral("viewMenu"));

    auto* help = menuBar()->addMenu(tr("&Help"));
    auto* readme = help->addAction(tr("CardSpot &Help"));
    readme->setShortcut(QKeySequence::HelpContents);
    readme->setIcon(themed_icon("help-contents", QStyle::SP_DialogHelpButton, this));
    connect(readme, &QAction::triggered, this,
            [] { QDesktopServices::openUrl(QUrl(QString::fromLatin1(kProjectUrl) + QStringLiteral("#readme"))); });
    help->addSeparator();
    auto* about_action = help->addAction(tr("&About CardSpot"));
    about_action->setMenuRole(QAction::AboutRole);
    connect(about_action, &QAction::triggered, this, &MainWindow::about);
    auto* about_qt = help->addAction(tr("About &Qt"));
    about_qt->setMenuRole(QAction::AboutQtRole);
    connect(about_qt, &QAction::triggered, qApp, &QApplication::aboutQt);
}

void MainWindow::build_toolbar() {
    auto* toolbar = addToolBar(tr("Main Toolbar"));
    toolbar->setObjectName(QStringLiteral("mainToolbar"));
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbar->addAction(start_action_);
    toolbar->addSeparator();
    auto* mode_label = new QLabel(tr("Mode:"), toolbar);
    mode_label->setContentsMargins(6, 0, 4, 0);
    toolbar->addWidget(mode_label);
    toolbar->addAction(dmr_action_);
    toolbar->addAction(p25_action_);
#if defined(Q_OS_MACOS)
    // macOS draws a checked toolbar button greyed out, as if disabled: mark the current mode plainly instead.
    for (QAction* mode : {dmr_action_, p25_action_}) {
        if (auto* button = qobject_cast<QToolButton*>(toolbar->widgetForAction(mode))) {
            button->setStyleSheet(QStringLiteral(
                "QToolButton { padding: 3px 10px; border: 1px solid transparent; border-radius: 5px; }"
                "QToolButton:checked { background: palette(highlight); color: palette(highlighted-text); }"
                "QToolButton:hover:!checked { border-color: palette(mid); }"));
        }
    }
#endif
    toolbar->addSeparator();
    toolbar->addAction(preferences_action_);
#if defined(Q_OS_MACOS)
    toolbar->installEventFilter(this);
#endif
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    // macOS: a double-click on the toolbar, away from its buttons, zooms the window like one on the title bar.
    if (event->type() == QEvent::MouseButtonDblClick) {
        auto* toolbar = qobject_cast<QToolBar*>(watched);
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (toolbar && mouse->button() == Qt::LeftButton
            && !qobject_cast<QToolButton*>(toolbar->childAt(mouse->position().toPoint()))) {
            title_bar_double_click(this);
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::build_central() {
    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(8, 8, 8, 4);
    layout->setSpacing(8);

    now_ = new NowPanel(central);
    layout->addWidget(now_);

    tabs_ = new QTabWidget(central);
    tabs_->setDocumentMode(true);
    heard_ = new HeardModel(HeardModel::Kind::Calls, this);
    pages_ = new HeardModel(HeardModel::Kind::Pages, this);
    heard_view_ = make_table(heard_, tabs_);
    pages_view_ = make_table(pages_, tabs_);
    const int digit = heard_view_->fontMetrics().horizontalAdvance(QLatin1Char('0'));
    heard_view_->setColumnWidth(HeardModel::Time, digit * 9);
    heard_view_->setColumnWidth(HeardModel::Callsign, digit * 14);
    heard_view_->setColumnWidth(HeardModel::Name, digit * 16);
    heard_view_->setColumnWidth(HeardModel::Country, digit * 12);
    heard_view_->setColumnWidth(HeardModel::Target, digit * 10);
    heard_view_->setColumnWidth(HeardModel::Slot, digit * 5);
    heard_view_->setColumnWidth(HeardModel::Source, digit * 8);
    heard_view_->setColumnWidth(HeardModel::Duration, digit * 8);
    heard_view_->setColumnWidth(HeardModel::Ber, digit * 6);
    heard_view_->setColumnWidth(HeardModel::Loss, digit * 6);
    // Never narrower than the column's title, or than "Network" in Source (macOS's fonts run wider).
    for (int column = 0; column < heard_->columnCount(); ++column) {
        const QString title = heard_->headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
        int wanted = heard_view_->horizontalHeader()->fontMetrics().horizontalAdvance(title) + digit * 3;
        if (column == HeardModel::Source) wanted = std::max(wanted, heard_view_->fontMetrics().horizontalAdvance(tr("Network")) + digit * 3);
        if (heard_view_->columnWidth(column) < wanted) heard_view_->setColumnWidth(column, wanted);
    }
    heard_view_->horizontalHeader()->setStretchLastSection(false);
    heard_view_->horizontalHeader()->setSectionResizeMode(HeardModel::Country, QHeaderView::Stretch);
    pages_view_->setColumnWidth(HeardModel::PageTime, digit * 10);
    pages_view_->setColumnWidth(HeardModel::Ric, digit * 10);
    connect(clear_action_, &QAction::triggered, this, [this] {
        heard_->clear();
        pages_->clear();
    });

    log_ = new QPlainTextEdit(tabs_);
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(5000);
    log_->setLineWrapMode(QPlainTextEdit::NoWrap);
    log_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    tabs_->addTab(heard_view_, tr("Last Heard"));
    tabs_->addTab(pages_view_, tr("Pages"));
    tabs_->addTab(log_, tr("Log"));
    layout->addWidget(tabs_, 1);
    setCentralWidget(central);

    // Station details, on a dock that can be closed or moved (View menu).
    auto* dock = new QDockWidget(tr("Station"), this);
    dock->setObjectName(QStringLiteral("stationDock"));
    dock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    // A white box like the on-air panel, top-aligned with it, holding a title and label/value rows. The titles line
    // up with the first line of their value when a value runs to two lines.
    dock->setTitleBarWidget(new QWidget(dock));   // no dock title bar: the box has its own heading
    auto* panel = new QWidget(dock);
    auto* outer = new QVBoxLayout(panel);
    outer->setContentsMargins(0, 8, 8, 4);
    auto* box = new QFrame(panel);
    box->setFrameShape(QFrame::StyledPanel);
    box->setAutoFillBackground(true);
    box->setBackgroundRole(QPalette::Base);
    outer->addWidget(box);
    auto* grid = new QGridLayout(box);
    grid->setContentsMargins(14, 12, 14, 12);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);
    auto* heading = new QLabel(tr("Station"), box);
    QFont heading_font = heading->font();
    heading_font.setBold(true);
    heading_font.setPointSizeF(heading_font.pointSizeF() * 1.15);
    heading->setFont(heading_font);
    grid->addWidget(heading, 0, 0, 1, 2);
    const char* const titles[InfoRowCount] = {QT_TR_NOOP("Modem"), QT_TR_NOOP("Firmware"), QT_TR_NOOP("Login"),
                                              QT_TR_NOOP("Frequency"), QT_TR_NOOP("DMR"), QT_TR_NOOP("P25"), QT_TR_NOOP("DAPNET")};
    for (int i = 0; i < InfoRowCount; ++i) {
        auto* title = new QLabel(tr(titles[i]), box);
        title->setForegroundRole(QPalette::PlaceholderText);
        title->setAlignment(Qt::AlignRight | Qt::AlignTop);
        info_[i] = new QLabel(box);
        info_[i]->setTextInteractionFlags(Qt::TextSelectableByMouse);
        info_[i]->setWordWrap(true);
        info_[i]->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        info_[i]->setMinimumWidth(200);
        grid->addWidget(title, i + 1, 0, Qt::AlignRight | Qt::AlignTop);
        grid->addWidget(info_[i], i + 1, 1, Qt::AlignTop);
    }
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(InfoRowCount + 1, 1);
    dock->setWidget(panel);
    addDockWidget(Qt::RightDockWidgetArea, dock);
    if (auto* view = menuBar()->findChild<QMenu*>(QStringLiteral("viewMenu"))) {
        auto* toggle = dock->toggleViewAction();
        toggle->setText(tr("&Station Details"));
        view->addAction(toggle);
    }
}

void MainWindow::build_status_bar() {
    modem_light_ = new StatusLight(tr("Modem"), this);
    net_light_ = new StatusLight(tr("DMR"), this);
    p25_light_ = new StatusLight(tr("P25"), this);
    dapnet_light_ = new StatusLight(tr("DAPNET"), this);
    statusBar()->addWidget(modem_light_);
    statusBar()->addWidget(net_light_);
    statusBar()->addWidget(p25_light_);
    statusBar()->addWidget(dapnet_light_);
}

void MainWindow::show_page(const QString& page) {
    if (page == QLatin1String("log")) tabs_->setCurrentIndex(2);
    else if (page == QLatin1String("pages")) tabs_->setCurrentIndex(1);
    else if (page == QLatin1String("preferences")) QTimer::singleShot(0, this, &MainWindow::open_preferences);
}

// ----------------------------------------------------------------------------------------------------------------
// Hotspot control
// ----------------------------------------------------------------------------------------------------------------

void MainWindow::start_hotspot() {
    running_settings_ = settings_;
    engine_.start(running_settings_, paths_);
}

void MainWindow::toggle_hotspot() {
    if (engine_.started()) {
        engine_.stop();
        statusBar()->showMessage(tr("Hotspot stopped"), 3000);
    } else {
        start_hotspot();
        statusBar()->showMessage(tr("Hotspot starting"), 3000);
    }
    refresh(true);
}

void MainWindow::switch_mode() {
    mode_changed(hotspot::swap_voice_mode(settings_));
}

void MainWindow::set_mode(bool p25) {
    if (settings_.p25_enabled == p25 && settings_.dmr_enabled == !p25) {
        refresh(true);   // already on: keep the button pressed in
        return;
    }
    settings_.dmr_enabled = !p25;
    settings_.p25_enabled = p25;
    mode_changed(p25 ? "P25" : "DMR");
}

// After DMR or P25 is switched on (each on its own frequency): save, and restart the hotspot if it is running.
void MainWindow::mode_changed(const std::string& mode) {
    save_settings();
    if (engine_.started()) start_hotspot();
    const std::string problem = hotspot::validate(settings_);
    if (problem.empty()) {
        statusBar()->showMessage(tr("%1 on %2").arg(QString::fromStdString(mode), mhz(hotspot::active_radio(settings_).rx_hz)), 4000);
    } else {
        statusBar()->showMessage(QStringLiteral("%1: %2").arg(QString::fromStdString(mode), QString::fromStdString(problem)), 6000);
    }
    refresh(true);
}

void MainWindow::open_preferences() {
    PreferencesDialog dialog(settings_, QString::fromStdString(paths_.p25.hosts_json),
                             QString::fromStdString(paths_.p25.private_hosts), this);
    if (dialog.exec() != QDialog::Accepted) return;
    settings_ = dialog.settings();
    save_settings();
    hotspot::Engine::apply_live_settings(settings_);
    // Only app settings changed (Normalise gain): no need to drop the network.
    if (!(engine_.started() && hotspot::same_radio_settings(running_settings_, settings_))) {
        start_hotspot();
        statusBar()->showMessage(tr("Saved: restarting the hotspot"), 4000);
    } else {
        statusBar()->showMessage(tr("Saved"), 3000);
    }
    refresh(true);
}

void MainWindow::save_settings() {
    std::string error;
    if (!hotspot::save_settings(dir_path("settings.conf").toStdString(), settings_, error)) {
        QMessageBox::warning(this, tr("CardSpot"), tr("Your settings could not be saved: %1").arg(QString::fromStdString(error)));
    }
}

void MainWindow::about() {
    QMessageBox box(this);
    box.setWindowTitle(tr("About CardSpot"));
    box.setIconPixmap(QIcon(QStringLiteral(":/cardspot.png")).pixmap(96, 96));
    box.setText(tr("<h3>CardSpot %1</h3><p>A DMR, P25 and POCSAG hotspot for an MMDVM modem.</p>")
                    .arg(QStringLiteral(CARDSPOT_VERSION)));
    box.setInformativeText(
        tr("<p>Built on MMDVMHost, P25Gateway and DAPNETGateway by Jonathan Naylor G4KLX.</p>"
           "<p>Copyright \u00a9 2026 Josh Murray M0JMO and contributors.<br>"
           "Licensed under the GNU General Public Licence, version 2 or later.</p>"
           "<p><a href=\"%1\">%1</a></p>")
            .arg(QString::fromLatin1(kProjectUrl)));
    box.exec();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    QSettings window_state;
    window_state.setValue(QStringLiteral("window/geometry"), saveGeometry());
    window_state.setValue(QStringLiteral("window/state"), saveState());
    timer_->stop();
    engine_.stop();
    event->accept();
}

// ----------------------------------------------------------------------------------------------------------------
// Showing what the hotspot is doing
// ----------------------------------------------------------------------------------------------------------------

void MainWindow::poll() {
    engine_.poll();
    const auto now = std::chrono::steady_clock::now();
    if (engine_.status().revision != shown_revision_) {
        refresh(true);
    } else if (now - last_refresh_ >= std::chrono::milliseconds(500)) {
        refresh(false);   // the call timer, and calls that have just passed the kerchunk limit
    }
}

void MainWindow::refresh(bool full) {
    last_refresh_ = std::chrono::steady_clock::now();
    refresh_now();
    if (!full) return;
    shown_revision_ = engine_.status().revision;

    const bool started = engine_.started();
    start_action_->setText(started ? tr("&Stop") : tr("&Start"));
    start_action_->setIcon(media_icon(started));
    start_action_->setToolTip(started ? tr("Stop the hotspot") : tr("Start the hotspot"));
    const bool dmr_only = settings_.dmr_enabled && !settings_.p25_enabled;
    mode_action_->setText(dmr_only ? tr("Switch to &P25") : tr("Switch to &DMR"));
    mode_action_->setToolTip(tr("Swap between DMR and P25, each on its own frequency"));
    dmr_action_->setChecked(settings_.dmr_enabled);
    p25_action_->setChecked(settings_.p25_enabled);

    refresh_lights();
    refresh_info();
    take_heard();
    take_log();
}

void MainWindow::refresh_now() {
    const auto& status = engine_.status();
    const hotspot::Call* call = nullptr;
    for (int slot = 2; slot >= 0; --slot) {
        if (status.active[slot] && hotspot::call_shown(status.calls[slot])) call = &status.calls[slot];
    }
    if (call) {
        now_->show_call(call, {}, {}, false);
        return;
    }

    const auto& s = settings_;
    QStringList where{mhz(hotspot::active_radio(s).rx_hz)};
    if (s.dmr_enabled) where << QString::fromStdString(s.network);
    if (s.p25_enabled) {
        where << (status.p25_link.empty() || status.p25_link == "Not linked" ? tr("P25 not linked")
                                                                              : tr("P25 %1").arg(QString::fromStdString(status.p25_link)));
    }
    if (s.pocsag_enabled) where << tr("POCSAG %1").arg(mhz(s.pocsag_frequency_hz));
    const QString where_text = where.join(QStringLiteral("  \u00b7  "));

    const bool dmr_ready = !s.dmr_enabled || status.net == hotspot::NetState::Connected;
    const bool p25_ready = !s.p25_enabled || status.p25_running;
    const bool dapnet_ready = !s.pocsag_enabled || status.dapnet_link == "Logged in";
    const bool ready = status.modem == hotspot::ModemState::Ready && dmr_ready && p25_ready && dapnet_ready;

    if (status.engine == hotspot::EngineState::NeedsSetup) {
        now_->show_call(nullptr, QString::fromStdString(status.problem),
                        tr("Open Preferences (%1) to finish setting up.").arg(preferences_action_->shortcut().toString(QKeySequence::NativeText)),
                        true);
    } else if (!engine_.started()) {
        now_->show_call(nullptr, tr("Stopped"), tr("Press Start to put the hotspot on air."), false);
    } else if (!status.problem.empty() && !ready) {
        const auto [main, detail] = split_problem(status.problem);
        now_->show_call(nullptr, main, detail.isEmpty() ? where_text : detail, true);
    } else if (ready) {
        now_->show_call(nullptr, tr("Listening"), where_text, false);
    } else {
        now_->show_call(nullptr, status.modem == hotspot::ModemState::Ready ? tr("Connecting\u2026") : tr("Starting\u2026"),
                        where_text, false);
    }
}

void MainWindow::refresh_lights() {
    using State = StatusLight::State;
    const auto& status = engine_.status();
    const auto& s = settings_;
    const bool started = engine_.started();

    const QString port = status.modem_port.empty() ? QString() : port_label(status.modem_port);
    switch (status.modem) {
        case hotspot::ModemState::Ready: modem_light_->set(State::Good, port, QString::fromStdString(status.modem_description)); break;
        case hotspot::ModemState::Opening: modem_light_->set(State::Busy, tr("Opening"), QString::fromStdString(status.modem_port)); break;
        case hotspot::ModemState::NotFound: modem_light_->set(State::Bad, tr("Not found"), tr("Plug in the modem, or pick its port in Preferences")); break;
        case hotspot::ModemState::Error: modem_light_->set(State::Bad, tr("Error"), QString::fromStdString(status.problem)); break;
        default: modem_light_->set(State::Off, started ? QString() : tr("Off")); break;
    }

    net_light_->setVisible(s.dmr_enabled);
    const QString server = QString::fromStdString(s.server);
    switch (status.net) {
        case hotspot::NetState::Connected: net_light_->set(State::Good, QString::fromStdString(s.network), server); break;
        case hotspot::NetState::Connecting: net_light_->set(State::Busy, tr("Connecting"), server); break;
        case hotspot::NetState::LoginFailed: net_light_->set(State::Bad, tr("Login refused"), tr("Check your DMR ID and password")); break;
        case hotspot::NetState::Error: net_light_->set(State::Bad, tr("Error"), server); break;
        default: net_light_->set(State::Off, tr("Off"), server); break;
    }

    p25_light_->setVisible(s.p25_enabled);
    if (!started || !status.p25_running) p25_light_->set(started ? State::Busy : State::Off, started ? tr("Starting") : tr("Off"));
    else p25_light_->set(State::Good, status.p25_link.empty() ? tr("Not linked") : QString::fromStdString(status.p25_link));

    dapnet_light_->setVisible(s.pocsag_enabled);
    if (!started || !status.dapnet_running) {
        dapnet_light_->set(started ? State::Busy : State::Off, started ? tr("Starting") : tr("Off"));
    } else {
        const std::string& link = status.dapnet_link;
        const State state = link == "Logged in" ? State::Good : link.find("refused") != std::string::npos ? State::Bad : State::Busy;
        dapnet_light_->set(state, link.empty() ? tr("Connecting") : QString::fromStdString(link),
                           QString::fromStdString(s.dapnet_server));
    }
}

void MainWindow::refresh_info() {
    const auto& status = engine_.status();
    const auto& s = settings_;
    info_[InfoModem]->setText(!status.modem_port.empty() ? port_label(status.modem_port)
                              : s.modem_port == "auto"   ? tr("Automatic: none found")
                                                         : tr("%1 (absent)").arg(port_label(s.modem_port)));
    info_[InfoModem]->setToolTip(QString::fromStdString(status.modem_port));
    info_[InfoFirmware]->setText(status.modem_description.empty() ? QStringLiteral("\u2014")
                                                                  : QString::fromStdString(status.modem_description));

    QString login = s.dmr_id ? QString::number(hotspot::login_id(s)) : tr("not set");
    if (!s.callsign.empty()) login = QString::fromStdString(s.callsign) + QStringLiteral("  ") + login;
    info_[InfoLogin]->setText(login);

    // What the modem is on now: P25's own frequency when P25 has one and DMR is off.
    const auto radio = hotspot::active_radio(s);
    QString frequency = s.duplex ? tr("RX %1\nTX %2, duplex").arg(mhz(radio.rx_hz), mhz(radio.tx_hz))
                                 : tr("%1, simplex").arg(mhz(radio.rx_hz));
    if (radio.rx_offset_hz || radio.tx_offset_hz) {
        frequency += tr("\nOffsets RX %1 Hz, TX %2 Hz").arg(radio.rx_offset_hz).arg(radio.tx_offset_hz);
    }
    info_[InfoFrequency]->setText(frequency);

    QString net = tr("Off");
    switch (status.net) {
        case hotspot::NetState::Connecting: net = tr("Connecting"); break;
        case hotspot::NetState::Connected: net = tr("Logged in"); break;
        case hotspot::NetState::LoginFailed: net = tr("Login refused"); break;
        case hotspot::NetState::Error: net = tr("Error"); break;
        default: break;
    }
    const QString server = s.port == 62031 ? QString::fromStdString(s.server)
                                           : QStringLiteral("%1:%2").arg(QString::fromStdString(s.server)).arg(s.port);
    info_[InfoDmr]->setText(s.dmr_enabled ? QStringLiteral("%1, %2\n%3  CC %4").arg(net, QString::fromStdString(s.network), server).arg(s.color_code)
                                          : tr("Off"));

    QString p25 = tr("Off");
    if (s.p25_enabled) {
        p25 = !status.p25_running ? tr("Gateway not running")
                                  : (status.p25_link.empty() ? tr("Not linked") : QString::fromStdString(status.p25_link));
        p25 += QStringLiteral("\nNAC %1").arg(s.p25_nac & 0xFFF, 3, 16, QLatin1Char('0')).toUpper();
        if (status.p25_reflectors >= 0) p25 += tr(", %1 reflectors").arg(status.p25_reflectors);
    }
    info_[InfoP25]->setText(p25);

    QString dapnet = tr("Off");
    if (s.pocsag_enabled) {
        dapnet = !status.dapnet_running ? tr("Gateway not running")
                                        : (status.dapnet_link.empty() ? tr("Connecting") : QString::fromStdString(status.dapnet_link));
        dapnet += QStringLiteral("\n%1, ").arg(mhz(s.pocsag_frequency_hz)) +
                  (status.pages_sent == 1 ? tr("1 page sent") : tr("%1 pages sent").arg(status.pages_sent));
    }
    info_[InfoDapnet]->setText(dapnet);
}

void MainWindow::take_heard() {
    const auto& heard = engine_.status().heard;   // newest first
    for (auto it = heard.rbegin(); it != heard.rend(); ++it) {
        if (it->ended <= last_heard_) continue;
        last_heard_ = it->ended;
        (it->page ? pages_ : heard_)->add(*it);
    }
}

void MainWindow::take_log() {
    const auto& log = engine_.status().log;   // newest last, at most Engine::kMaxLog lines
    if (log.empty()) return;
    size_t first = 0;
    if (log.size() > last_log_size_ && last_log_size_ < hotspot::Engine::kMaxLog && !last_log_line_.empty() &&
        log[last_log_size_ - 1] == last_log_line_) {
        first = last_log_size_;   // still filling up: the new lines are the ones past where we were
    } else if (!last_log_line_.empty()) {
        // Full: carry on after the last line shown.
        first = log.size();
        for (size_t i = log.size(); i-- > 0;) {
            if (log[i] == last_log_line_) {
                first = i + 1;
                break;
            }
        }
        if (first == log.size() && log.back() != last_log_line_) first = 0;
    }
    if (first >= log.size()) return;

    auto* bar = log_->verticalScrollBar();
    const bool at_end = bar->value() >= bar->maximum() - 4;
    for (size_t i = first; i < log.size(); ++i) log_->appendPlainText(QString::fromStdString(log[i]));
    if (at_end) bar->setValue(bar->maximum());
    last_log_size_ = log.size();
    last_log_line_ = log.back();
}

} // namespace desktop
