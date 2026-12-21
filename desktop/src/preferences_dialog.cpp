/*
 * SPDX-FileCopyrightText: 2026 Josh Murray
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "preferences_dialog.h"

#ifdef CARDSPOT_BLUETOOTH
#include "ble_modem.h"
#endif

#include "hotspot/hotspot_engine.h"
#include "p25_talkgroups.h"
#include "settings_form.h"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSlider>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace desktop {
namespace {

constexpr int kMaxOffsetHz = 9999;

QDoubleSpinBox* frequency_box(QWidget* parent) {
    auto* box = new QDoubleSpinBox(parent);
    box->setDecimals(4);
    box->setRange(100.0, 1000.0);
    box->setSingleStep(0.0125);
    box->setSuffix(QStringLiteral(" MHz"));
    box->setAccelerated(true);
    box->setMinimumWidth(140);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return box;
}

double to_mhz(uint32_t hz) { return hz / 1e6; }
uint32_t to_hz(const QDoubleSpinBox* box) { return static_cast<uint32_t>(std::llround(box->value() * 1e4)) * 100U; }

QSpinBox* offset_box(QWidget* parent) {
    auto* box = new QSpinBox(parent);
    box->setRange(-kMaxOffsetHz, kMaxOffsetHz);
    box->setSuffix(QStringLiteral(" Hz"));
    box->setSingleStep(10);
    box->setMinimumWidth(110);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return box;
}

// A page for a tab: a form with a little room around it, top-aligned.
QFormLayout* page_form(QWidget* page) {
    auto* outer = new QVBoxLayout(page);
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::DontWrapRows);
    outer->addLayout(form);
    outer->addStretch(1);
    return form;
}

QLabel* note(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setForegroundRole(QPalette::PlaceholderText);
    return label;
}

} // namespace

PreferencesDialog::PreferencesDialog(const hotspot::Settings& settings, const QString& p25_hosts_json,
                                     const QString& p25_private_hosts, QWidget* parent)
    : QDialog(parent), original_(settings), p25_hosts_json_(p25_hosts_json), p25_private_hosts_(p25_private_hosts) {
    setWindowTitle(tr("Preferences"));

    tabs_ = new QTabWidget(this);
    tabs_->addTab(build_station(), tr("Station"));
    tabs_->addTab(build_dmr(), tr("DMR"));
    tabs_->addTab(build_p25(), tr("P25"));
    tabs_->addTab(build_pocsag(), tr("POCSAG"));
    tabs_->addTab(build_modem(), tr("Modem"));

    problem_ = new QLabel(this);
    problem_->setWordWrap(true);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(tabs_);
    layout->addWidget(problem_);
    layout->addWidget(buttons);

    load(settings);

    // Keep the enabled fields and the "can't start yet" line up to date as things change.
    for (auto* box : findChildren<QCheckBox*>()) connect(box, &QCheckBox::toggled, this, [this] { update_enabled(); update_problem(); });
    for (auto* edit : findChildren<QLineEdit*>()) connect(edit, &QLineEdit::textChanged, this, [this] { update_problem(); });
    for (auto* box : findChildren<QDoubleSpinBox*>()) connect(box, &QDoubleSpinBox::valueChanged, this, [this] { update_problem(); });
    // Wide enough for the longest thing a box can show ("None", "65535"): macOS's size hints leave the special text
    // out and clip it.
    for (auto* box : findChildren<QSpinBox*>()) {
        const QFontMetrics metrics(box->font());
        const QString longest = box->prefix() + QString::number(box->maximum()) + box->suffix();
        const int text = std::max(metrics.horizontalAdvance(box->specialValueText()), metrics.horizontalAdvance(longest));
        const int wanted = text + metrics.horizontalAdvance(QLatin1Char('0')) * 2 + box->style()->pixelMetric(QStyle::PM_ScrollBarExtent) + 16;
        if (box->minimumWidth() < wanted) box->setMinimumWidth(wanted);
    }
    update_enabled();
    update_problem();
    resize(sizeHint().expandedTo(QSize(520, 0)));
}

QWidget* PreferencesDialog::build_station() {
    auto* page = new QWidget;
    auto* form = page_form(page);

    callsign_ = new QLineEdit(page);
    callsign_->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[A-Za-z0-9/]{0,10}")), callsign_));
    callsign_->setPlaceholderText(tr("e.g. M0ABC"));
    callsign_->setMaximumWidth(140);
    connect(callsign_, &QLineEdit::textEdited, callsign_, [this](const QString& text) {
        const int at = callsign_->cursorPosition();
        callsign_->setText(text.toUpper());
        callsign_->setCursorPosition(at);
    });
    form->addRow(tr("&Callsign:"), callsign_);

    dmr_id_ = new QLineEdit(page);
    dmr_id_->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9]{0,7}")), dmr_id_));
    dmr_id_->setPlaceholderText(tr("7 digits, from radioid.net"));
    dmr_id_->setMaximumWidth(140);
    form->addRow(tr("DMR &ID:"), dmr_id_);

    essid_ = new QSpinBox(page);
    essid_->setRange(0, 99);
    essid_->setSpecialValueText(tr("None"));
    essid_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    essid_->setToolTip(tr("Two digits added to your DMR ID, so you can run more than one hotspot"));
    form->addRow(tr("&ESSID:"), essid_);

    auto* radio = new QGroupBox(tr("Frequency"), page);
    auto* radio_form = new QFormLayout(radio);
    duplex_ = new QCheckBox(tr("&Duplex (separate receive and transmit frequencies)"), radio);
    rx_freq_ = frequency_box(radio);
    tx_freq_ = frequency_box(radio);
    radio_form->addRow(QString(), duplex_);
    radio_form->addRow(tr("&Receive:"), rx_freq_);
    radio_form->addRow(tr("&Transmit:"), tx_freq_);
    radio_form->addRow(note(tr("Used by DMR, and by P25 unless P25 has its own frequency."), radio));
    form->addRow(radio);
    return page;
}

QWidget* PreferencesDialog::build_dmr() {
    auto* page = new QWidget;
    auto* form = page_form(page);

    dmr_enabled_ = new QCheckBox(tr("&Enable DMR"), page);
    form->addRow(dmr_enabled_);

    network_ = new QComboBox(page);
    for (const auto& preset : model::network_presets()) network_->addItem(QString::fromUtf8(preset.name));
    form->addRow(tr("&Network:"), network_);

    server_ = new QLineEdit(page);
    form->addRow(tr("&Server:"), server_);
    port_ = new QSpinBox(page);
    port_->setRange(1, 65535);
    port_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    form->addRow(tr("&Port:"), port_);
    connect(network_, &QComboBox::currentIndexChanged, this, [this](int index) {
        const auto& presets = model::network_presets();
        if (index < 0 || index >= static_cast<int>(presets.size())) return;
        const auto& preset = presets[static_cast<size_t>(index)];
        if (preset.server[0] != '\0') {
            server_->setText(QString::fromUtf8(preset.server));
            port_->setValue(preset.port);
        }
        update_enabled();
    });

    password_ = new QLineEdit(page);
    password_->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    password_->setPlaceholderText(tr("Your hotspot password for this network"));
    form->addRow(tr("Pass&word:"), password_);

    options_ = new QLineEdit(page);
    options_->setPlaceholderText(tr("Optional"));
    options_->setToolTip(tr("Sent to the network when logging in, for example to set static talkgroups"));
    form->addRow(tr("&Options:"), options_);

    colour_code_ = new QSpinBox(page);
    colour_code_->setRange(0, 15);
    colour_code_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    form->addRow(tr("&Colour code:"), colour_code_);

    normalise_gain_ = new QCheckBox(tr("Nor&malise caller volume"), page);
    form->addRow(normalise_gain_);
    form->addRow(note(tr("Evens out loud and quiet callers from the network, so you don't have to keep "
                         "reaching for the volume knob."), page));
    return page;
}

QWidget* PreferencesDialog::build_p25() {
    auto* page = new QWidget;
    auto* form = page_form(page);

    p25_enabled_ = new QCheckBox(tr("&Enable P25"), page);
    form->addRow(p25_enabled_);

    p25_nac_ = new QLineEdit(page);
    p25_nac_->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9A-Fa-f]{0,3}")), p25_nac_));
    p25_nac_->setMaximumWidth(80);
    p25_nac_->setToolTip(tr("Network access code, 3 hex digits (293 is the usual default)"));
    form->addRow(tr("&NAC:"), p25_nac_);

    p25_talkgroup_ = new QComboBox(page);
    p25_talkgroup_->setEditable(true);
    p25_talkgroup_->setInsertPolicy(QComboBox::NoInsert);
    p25_talkgroup_->setMaxVisibleItems(20);
    p25_talkgroup_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    p25_talkgroup_->addItem(tr("None (link from your radio)"), 0U);
    for (const auto& tg : model::load_p25_talkgroups(p25_hosts_json_.toStdString(), p25_private_hosts_.toStdString())) {
        p25_talkgroup_->addItem(QStringLiteral("%1  %2").arg(tg.number).arg(QString::fromStdString(tg.label)), tg.number);
    }
    p25_talkgroup_->completer()->setFilterMode(Qt::MatchContains);
    p25_talkgroup_->completer()->setCompletionMode(QCompleter::PopupCompletion);
    form->addRow(tr("&Talkgroup:"), p25_talkgroup_);
    if (p25_talkgroup_->count() <= 2) {
        form->addRow(note(tr("The reflector list downloads from DVRef once P25 is on. You can also type a "
                             "talkgroup number."), page));
    }

    auto* own = new QGroupBox(tr("Frequency"), page);
    auto* own_form = new QFormLayout(own);
    p25_own_freq_ = new QCheckBox(tr("&Use its own frequency"), own);
    p25_rx_freq_ = frequency_box(own);
    p25_tx_freq_ = frequency_box(own);
    p25_rx_offset_ = offset_box(own);
    p25_tx_offset_ = offset_box(own);
    own_form->addRow(QString(), p25_own_freq_);
    own_form->addRow(tr("&Receive:"), p25_rx_freq_);
    own_form->addRow(tr("Tr&ansmit:"), p25_tx_freq_);
    own_form->addRow(tr("RX offset:"), p25_rx_offset_);
    own_form->addRow(tr("TX offset:"), p25_tx_offset_);
    own_form->addRow(note(tr("For P25 on another band from DMR (VHF, say). The modem has one frequency at a time, "
                             "so DMR must be off while P25 uses its own: Hotspot \u2192 Switch to DMR/P25 (Ctrl+M) swaps them."), own));
    form->addRow(own);
    return page;
}

QWidget* PreferencesDialog::build_pocsag() {
    auto* page = new QWidget;
    auto* form = page_form(page);

    pocsag_enabled_ = new QCheckBox(tr("&Enable POCSAG paging from DAPNET"), page);
    form->addRow(pocsag_enabled_);
    pocsag_freq_ = frequency_box(page);
    form->addRow(tr("&Frequency:"), pocsag_freq_);
    dapnet_key_ = new QLineEdit(page);
    dapnet_key_->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    dapnet_key_->setPlaceholderText(tr("From your transmitter's entry on hampager.de"));
    form->addRow(tr("&Auth key:"), dapnet_key_);
    dapnet_server_ = new QLineEdit(page);
    form->addRow(tr("&Server:"), dapnet_server_);
    dapnet_port_ = new QSpinBox(page);
    dapnet_port_->setRange(1, 65535);
    dapnet_port_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    form->addRow(tr("&Port:"), dapnet_port_);
    return page;
}

QWidget* PreferencesDialog::build_modem() {
    auto* page = new QWidget;
    auto* form = page_form(page);

    modem_ = new QComboBox(page);
    modem_->setEditable(true);
    modem_->setInsertPolicy(QComboBox::NoInsert);
    modem_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* refresh = new QPushButton(tr("&Refresh"), page);
    connect(refresh, &QPushButton::clicked, this, [this] { refresh_modems(current_modem()); });
#ifdef CARDSPOT_BLUETOOTH
    auto* bluetooth = new QPushButton(tr("&Bluetooth\u2026"), page);
    bluetooth->setToolTip(tr("Use the hotspot's bridge over Bluetooth LE"));
    connect(bluetooth, &QPushButton::clicked, this, [this] {
        ble::ScanDialog scan(this);
        if (scan.exec() != QDialog::Accepted || scan.selected_id().isEmpty()) return;
        ble::remember(scan.selected_id(), scan.selected_name());
        refresh_modems(ble::setting_for(scan.selected_id()));
    });
#endif
    auto* row = new QHBoxLayout;
    row->addWidget(modem_, 1);
    row->addWidget(refresh);
#ifdef CARDSPOT_BLUETOOTH
    row->addWidget(bluetooth);
#endif
    form->addRow(tr("Port:"), row);
#if defined(Q_OS_MACOS)
    form->addRow(note(tr("Automatic picks the first USB modem (/dev/cu.usbmodem\u2026). "
                         "Bluetooth finds the ESP32-S3 bridge nearby."), page));
#else
    form->addRow(note(tr("Automatic picks the ESP32-S3 bridge if it is plugged in, otherwise the first USB modem. "
                         "You need to be in the dialout group, or have CardSpot's udev rule installed."), page));
#endif

    rx_offset_ = offset_box(page);
    tx_offset_ = offset_box(page);
    form->addRow(tr("R&X offset:"), rx_offset_);
    form->addRow(tr("T&X offset:"), tx_offset_);

    tx_level_ = new QSlider(Qt::Horizontal, page);
    tx_level_->setRange(0, 100);
    tx_level_->setPageStep(5);
    tx_level_value_ = new QLabel(page);
    tx_level_value_->setMinimumWidth(40);
    connect(tx_level_, &QSlider::valueChanged, this, [this](int value) { tx_level_value_->setText(QStringLiteral("%1%").arg(value)); });
    auto* level = new QHBoxLayout;
    level->addWidget(tx_level_, 1);
    level->addWidget(tx_level_value_);
    form->addRow(tr("TX level:"), level);

    oled_rotate_ = new QComboBox(page);
    oled_rotate_->addItem(tr("As set on the bridge"), -1);
    oled_rotate_->addItem(tr("Normal"), 0);
    oled_rotate_->addItem(tr("Upside down"), 180);
    oled_rotate_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    form->addRow(tr("O&LED:"), oled_rotate_);
    form->addRow(note(tr("For the ESP32-S3 bridge: sent to it each time the hotspot starts."), page));
    return page;
}

// The modem setting the combo box shows: an item's own setting, or what was typed.
QString PreferencesDialog::current_modem() const {
    const int index = modem_->currentIndex();
    const QString text = modem_->currentText().trimmed();
    if (index >= 0 && text == modem_->itemText(index)) return modem_->itemData(index).toString();
    return text.isEmpty() ? QStringLiteral("auto") : text;
}

void PreferencesDialog::refresh_modems(const QString& requested) {
#ifdef CARDSPOT_BLUETOOTH
    const QString& keep = requested;
#else
    // A Bluetooth setting from a build that had it: this one doesn't, so it means automatic.
    const QString keep = requested.startsWith(QLatin1String("ble:")) ? QStringLiteral("auto") : requested;
#endif
    modem_->clear();
    modem_->addItem(tr("Automatic"), QStringLiteral("auto"));
    for (const auto& port : hotspot::Engine::find_modems()) {
        modem_->addItem(QStringLiteral("%1  (%2)").arg(QString::fromStdString(port.label), QString::fromStdString(port.path)),
                        QString::fromStdString(port.path));
    }
#ifdef CARDSPOT_BLUETOOTH
    for (const auto& [id, name] : ble::known_devices())
        modem_->addItem(tr("Bluetooth: %1").arg(name.isEmpty() ? id : name), ble::setting_for(id));
#endif
    const int found = modem_->findData(keep);
    if (keep.isEmpty() || keep == QLatin1String("auto")) modem_->setCurrentIndex(0);
    else if (found >= 0) modem_->setCurrentIndex(found);
    else if (modem_->findText(keep) >= 0) modem_->setCurrentIndex(modem_->findText(keep));
    else modem_->setEditText(keep);
}

void PreferencesDialog::load(const hotspot::Settings& s) {
    callsign_->setText(QString::fromStdString(s.callsign));
    dmr_id_->setText(s.dmr_id ? QString::number(s.dmr_id) : QString());
    essid_->setValue(s.essid);
    duplex_->setChecked(s.duplex);
    rx_freq_->setValue(to_mhz(s.rx_frequency_hz));
    tx_freq_->setValue(to_mhz(s.tx_frequency_hz));

    dmr_enabled_->setChecked(s.dmr_enabled);
    const int preset = network_->findText(QString::fromStdString(s.network));
    {
        QSignalBlocker block(network_);   // don't let the preset overwrite a saved server
        network_->setCurrentIndex(preset >= 0 ? preset : network_->count() - 1);
    }
    server_->setText(QString::fromStdString(s.server));
    port_->setValue(s.port);
    password_->setText(QString::fromStdString(s.password));
    options_->setText(QString::fromStdString(s.options));
    colour_code_->setValue(s.color_code);
    normalise_gain_->setChecked(s.normalise_gain);

    p25_enabled_->setChecked(s.p25_enabled);
    p25_nac_->setText(QStringLiteral("%1").arg(s.p25_nac & 0xFFF, 3, 16, QLatin1Char('0')).toUpper());
    const int tg = p25_talkgroup_->findData(s.p25_talkgroup);
    if (tg >= 0) p25_talkgroup_->setCurrentIndex(tg);
    else p25_talkgroup_->setEditText(QString::number(s.p25_talkgroup));
    p25_own_freq_->setChecked(hotspot::p25_own_frequency(s));
    p25_rx_freq_->setValue(to_mhz(s.p25_rx_frequency_hz ? s.p25_rx_frequency_hz : s.rx_frequency_hz));
    p25_tx_freq_->setValue(to_mhz(s.p25_tx_frequency_hz ? s.p25_tx_frequency_hz : s.tx_frequency_hz));
    p25_rx_offset_->setValue(s.p25_rx_offset_hz);
    p25_tx_offset_->setValue(s.p25_tx_offset_hz);

    pocsag_enabled_->setChecked(s.pocsag_enabled);
    pocsag_freq_->setValue(to_mhz(s.pocsag_frequency_hz));
    dapnet_key_->setText(QString::fromStdString(s.dapnet_auth_key));
    dapnet_server_->setText(QString::fromStdString(s.dapnet_server));
    dapnet_port_->setValue(s.dapnet_port);

    refresh_modems(QString::fromStdString(s.modem_port));
    rx_offset_->setValue(s.rx_offset_hz);
    tx_offset_->setValue(s.tx_offset_hz);
    tx_level_->setValue(s.tx_level);
    tx_level_value_->setText(QStringLiteral("%1%").arg(s.tx_level));
    oled_rotate_->setCurrentIndex(std::max(0, oled_rotate_->findData(s.oled_rotate)));
}

hotspot::Settings PreferencesDialog::settings() const {
    hotspot::Settings s = original_;   // keeps what the dialog doesn't show (Dim screen)
    s.callsign = callsign_->text().trimmed().toUpper().toStdString();
    s.dmr_id = dmr_id_->text().toUInt();
    s.essid = essid_->value();
    s.duplex = duplex_->isChecked();
    s.rx_frequency_hz = to_hz(rx_freq_);
    s.tx_frequency_hz = s.duplex ? to_hz(tx_freq_) : s.rx_frequency_hz;

    s.dmr_enabled = dmr_enabled_->isChecked();
    s.network = network_->currentText().toStdString();
    s.server = server_->text().trimmed().toStdString();
    s.port = static_cast<uint16_t>(port_->value());
    s.password = password_->text().toStdString();
    s.options = options_->text().trimmed().toStdString();
    s.color_code = colour_code_->value();
    s.normalise_gain = normalise_gain_->isChecked();

    s.p25_enabled = p25_enabled_->isChecked();
    s.p25_nac = p25_nac_->text().toInt(nullptr, 16) & 0xFFF;
    {
        const int index = p25_talkgroup_->currentIndex();
        const QString text = p25_talkgroup_->currentText().trimmed();
        if (index >= 0 && text == p25_talkgroup_->itemText(index)) {
            s.p25_talkgroup = p25_talkgroup_->itemData(index).toUInt();
        } else {
            // Typed: the number at the start.
            static const QRegularExpression leading(QStringLiteral("^\\s*(\\d+)"));
            const auto match = leading.match(text);
            s.p25_talkgroup = match.hasMatch() ? match.captured(1).toUInt() : 0U;
        }
    }
    if (p25_own_freq_->isChecked()) {
        s.p25_rx_frequency_hz = to_hz(p25_rx_freq_);
        s.p25_tx_frequency_hz = s.duplex ? to_hz(p25_tx_freq_) : s.p25_rx_frequency_hz;
    } else {
        s.p25_rx_frequency_hz = 0U;
        s.p25_tx_frequency_hz = 0U;
    }
    s.p25_rx_offset_hz = p25_rx_offset_->value();
    s.p25_tx_offset_hz = p25_tx_offset_->value();

    s.pocsag_enabled = pocsag_enabled_->isChecked();
    s.pocsag_frequency_hz = to_hz(pocsag_freq_);
    s.dapnet_auth_key = dapnet_key_->text().trimmed().toStdString();
    s.dapnet_server = dapnet_server_->text().trimmed().toStdString();
    s.dapnet_port = static_cast<uint16_t>(dapnet_port_->value());

    {
        s.modem_port = current_modem().toStdString();
    }
    s.rx_offset_hz = rx_offset_->value();
    s.tx_offset_hz = tx_offset_->value();
    s.tx_level = tx_level_->value();
    s.oled_rotate = oled_rotate_->currentData().toInt();
    return s;
}

void PreferencesDialog::update_enabled() {
    tx_freq_->setEnabled(duplex_->isChecked());

    const bool dmr = dmr_enabled_->isChecked();
    const bool custom = network_->currentIndex() == network_->count() - 1;
    for (QWidget* w : {static_cast<QWidget*>(network_), static_cast<QWidget*>(password_), static_cast<QWidget*>(options_),
                       static_cast<QWidget*>(colour_code_), static_cast<QWidget*>(normalise_gain_)}) {
        w->setEnabled(dmr);
    }
    server_->setEnabled(dmr && custom);
    port_->setEnabled(dmr && custom);

    const bool p25 = p25_enabled_->isChecked();
    p25_nac_->setEnabled(p25);
    p25_talkgroup_->setEnabled(p25);
    p25_own_freq_->setEnabled(p25);
    const bool own = p25 && p25_own_freq_->isChecked();
    p25_rx_freq_->setEnabled(own);
    p25_tx_freq_->setEnabled(own && duplex_->isChecked());
    p25_rx_offset_->setEnabled(own);
    p25_tx_offset_->setEnabled(own);

    const bool pocsag = pocsag_enabled_->isChecked();
    for (QWidget* w : {static_cast<QWidget*>(pocsag_freq_), static_cast<QWidget*>(dapnet_key_),
                       static_cast<QWidget*>(dapnet_server_), static_cast<QWidget*>(dapnet_port_)}) {
        w->setEnabled(pocsag);
    }
}

void PreferencesDialog::update_problem() {
    QString problem = QString::fromStdString(hotspot::validate(settings()));
    problem.replace(QStringLiteral(": M swaps"), tr(": use Hotspot \u2192 Switch to DMR/P25"));
    if (problem.isEmpty()) {
        problem_->clear();
        problem_->hide();
    } else {
        problem_->setText(tr("\u26a0 The hotspot can't start yet: %1.").arg(problem));
        problem_->show();
    }
}

} // namespace desktop
