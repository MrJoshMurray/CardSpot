// CardSpot desktop: the hotspot's modem over Bluetooth LE.
//
// Marrold's ESP32-S3 bridge offers the modem's serial link over the Nordic UART Service as well as USB. A modem
// setting of "ble:<id>" (the bridge's Bluetooth address, or on macOS the UUID the system gives it) makes MMDVMHost
// use this link instead of a serial port. The bridge pairs with a passkey (123456 unless changed): macOS asks for it
// itself, and on Linux CardSpot pairs through BlueZ (bluez_pair.h).
#pragma once

#include <QDialog>
#include <QList>
#include <QPair>
#include <QString>

class QBluetoothDeviceDiscoveryAgent;
class QBluetoothDeviceInfo;
class QDialogButtonBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace ble {

constexpr const char* kScheme = "ble";

// Lets the hotspot open "ble:..." modem settings. Call once, from the GUI thread, before starting the hotspot.
void register_port();

// Bridges picked before, as (id, name), and the name for an id ("" if unknown).
QList<QPair<QString, QString>> known_devices();
QString device_name(const QString& id);
void remember(const QString& id, const QString& name);

// "ble:<id>" for a modem setting, and back ("" when the setting is not a Bluetooth one).
QString setting_for(const QString& id);
QString id_from_setting(const QString& setting);

// Looks for bridges nearby and lets the user pick one.
class ScanDialog : public QDialog {
    Q_OBJECT
public:
    explicit ScanDialog(QWidget* parent = nullptr);

    QString selected_id() const;
    QString selected_name() const;

private:
    void scan();
    void finished();
    void use();
    void add(const QBluetoothDeviceInfo& info);

    QBluetoothDeviceDiscoveryAgent* agent_{nullptr};
    QListWidget* list_{nullptr};
    QLabel* status_{nullptr};
    QPushButton* again_{nullptr};
    QDialogButtonBox* buttons_{nullptr};
    bool pairing_{false};
};

} // namespace ble
