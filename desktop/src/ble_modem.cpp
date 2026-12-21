// CardSpot desktop: the hotspot's modem over Bluetooth LE (see ble_modem.h).
//
// MMDVMHost runs on its own thread and talks to an IModemPort: read() takes what has arrived (0 when nothing has),
// write() hands bytes over. Qt Bluetooth wants the GUI thread's event loop, so a Link object lives there and the
// two sides meet in a Shared buffer.
#include "ble_modem.h"
#if defined(Q_OS_LINUX)
#include "bluez_pair.h"
#endif

#include "hotspot/hotspot_engine.h"

#include "Log.h"
#include "ModemPort.h"

#include <QApplication>
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#include <QPermissions>
#endif
#include <QBluetoothAddress>
#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothDeviceInfo>
#include <QBluetoothLocalDevice>
#include <QBluetoothUuid>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLoggingCategory>
#include <QLowEnergyController>
#include <QLowEnergyService>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QSocketNotifier>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

bool MMDVMHostStopRequested();

Q_LOGGING_CATEGORY(lcBle, "cardspot.bluetooth")

namespace ble {
namespace {

// The Nordic UART Service, as the bridge firmware offers it.
const QBluetoothUuid kService(QStringLiteral("6e400001-b5a3-f393-e0a9-e50e24dcca9e"));
const QBluetoothUuid kRx(QStringLiteral("6e400002-b5a3-f393-e0a9-e50e24dcca9e"));   // we write
const QBluetoothUuid kTx(QStringLiteral("6e400003-b5a3-f393-e0a9-e50e24dcca9e"));   // it notifies
const QString kNamePrefix = QStringLiteral("ESP32-S3-BRIDGE");

// How long open() waits: long enough for someone to type the passkey the first time.
constexpr auto kOpenTimeout = std::chrono::seconds(90);
constexpr int kFindMs = 10000;   // looking for the bridge before connecting
constexpr int kConnectMs = 20000;
const std::string kPairFirst = "not paired: pick it again in Preferences \u2192 Bluetooth\u2026 to pair it";
constexpr auto kRetryGap = std::chrono::seconds(30);   // between connection attempts

QString id_of(const QBluetoothDeviceInfo& info) {
#if defined(Q_OS_MACOS) || defined(Q_OS_IOS)
    return info.deviceUuid().toString(QUuid::WithoutBraces).toUpper();   // macOS hides Bluetooth addresses
#else
    return info.address().toString();
#endif
}

// Since Qt 6.5 an app must ask for Bluetooth itself (macOS shows its prompt only then; until it is asked, discovery
// just fails with MissingPermissionsError). Calls `then` with true once allowed, false if refused.
void with_bluetooth_permission(QObject* context, std::function<void(bool)> then) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const QBluetoothPermission permission;
    switch (qApp->checkPermission(permission)) {
        case Qt::PermissionStatus::Granted: then(true); return;
        case Qt::PermissionStatus::Denied: then(false); return;
        case Qt::PermissionStatus::Undetermined:
            qApp->requestPermission(permission, context, [then](const QPermission& asked) {
                then(asked.status() == Qt::PermissionStatus::Granted);
            });
            return;
    }
#else
    Q_UNUSED(context);
#endif
    then(true);
}

// By name or by the serial service. Not by core configuration: BlueZ can report a device it has cached as Unknown.
bool is_bridge(const QBluetoothDeviceInfo& info) {
    const bool bridge = info.name().startsWith(kNamePrefix) || info.serviceUuids().contains(kService);
    qCDebug(lcBle) << "found" << info.name() << info.address().toString() << info.deviceUuid() << info.serviceUuids()
                   << "core" << int(info.coreConfigurations()) << (bridge ? "(bridge)" : "");
    return bridge;
}

// What the host thread and the GUI thread share for one connection.
struct Shared {
    enum class State { Opening, Ready, Failed, Lost, Closed };

    std::mutex mutex;
    std::condition_variable changed;
    State state{State::Opening};
    std::string problem;              // why it failed or was lost, in words for the user
    std::vector<std::string> notes;   // progress for the log, written out by the host thread
    std::deque<unsigned char> rx;

    void set(State next, const std::string& why = {}) {
        std::lock_guard<std::mutex> lock(mutex);
        if (state == State::Closed || state == State::Failed || state == State::Lost) return;   // the first word stands
        state = next;
        if (!why.empty()) problem = why;
        changed.notify_all();
    }
    void note(const std::string& text) {
        std::lock_guard<std::mutex> lock(mutex);
        notes.push_back(text);
    }
    void arrived(const QByteArray& data) {
        std::lock_guard<std::mutex> lock(mutex);
        rx.insert(rx.end(), data.begin(), data.end());
        changed.notify_all();
    }
};

// One connection to a bridge, on the GUI thread.
class Link : public QObject {
public:
    explicit Link(std::shared_ptr<Shared> shared) : shared_(std::move(shared)) {}
    virtual void start() = 0;
    virtual void send(const QByteArray& data) = 0;

protected:
    std::shared_ptr<Shared> shared_;
};

// The real thing: Qt Bluetooth (BlueZ on Linux, Core Bluetooth on macOS).
class BluetoothLink : public Link {
public:
    BluetoothLink(std::shared_ptr<Shared> shared, QString id) : Link(std::move(shared)), id_(std::move(id)) {}

    void start() override {
        name_ = device_name(id_);
        if (name_.isEmpty()) name_ = id_;
        with_bluetooth_permission(this, [this](bool allowed) {
            if (allowed) find();
            else shared_->set(Shared::State::Failed, "CardSpot isn't allowed to use Bluetooth: check your privacy settings");
        });
    }

private:
    void find() {
        const QBluetoothLocalDevice local;
        if (!local.isValid() || local.hostMode() == QBluetoothLocalDevice::HostPoweredOff) {
            shared_->set(Shared::State::Failed, "Bluetooth is off: turn it on to use " + name_.toStdString());
            return;
        }
        // Find it first: the system then knows it (macOS will only connect to a device it has seen this run).
        agent_ = new QBluetoothDeviceDiscoveryAgent(this);
        agent_->setLowEnergyDiscoveryTimeout(kFindMs);
        connect(agent_, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, [this](const QBluetoothDeviceInfo& info) {
            if (id_of(info) == id_ && !found_) {
                found_ = true;
                agent_->stop();
                connect_to(info);
            }
        });
        connect(agent_, &QBluetoothDeviceDiscoveryAgent::finished, this, [this] { not_seen(); });
        connect(agent_, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this, [this] { not_seen(); });
        shared_->note("Bluetooth: looking for " + name_.toStdString());
        agent_->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
    }

public:
    void send(const QByteArray& data) override {
        out_.append(data);
        flush();
    }

private:
    void not_seen() {
        if (found_) return;
        found_ = true;
        // Not advertising (or already connected to this computer): try it anyway, by what we know of it.
#if defined(Q_OS_MACOS) || defined(Q_OS_IOS)
        QBluetoothDeviceInfo info(QBluetoothUuid(id_), name_, 0);
#else
        QBluetoothDeviceInfo info(QBluetoothAddress(id_), name_, 0);
#endif
        info.setCoreConfigurations(QBluetoothDeviceInfo::LowEnergyCoreConfiguration);
        connect_to(info);
    }

    // Linux: the bridge drops a link that isn't paired, and BlueZ won't reliably ask for the passkey by itself, so
    // pair first with our own agent and the remembered passkey (the picker asks for another if that's refused).
    // macOS pairs by itself on the first write, which goes with a reply for that reason, and shows its own dialog.
    void connect_to(const QBluetoothDeviceInfo& info) {
#if defined(Q_OS_LINUX)
        if (bluez::available() && !bluez::paired(id_)) {
            shared_->note("Bluetooth: pairing with " + name_.toStdString());
            QPointer<BluetoothLink> self(this);
            bluez::pair(id_, name_, nullptr, [self, info](const QString& error) {
                if (!self) return;
                if (error.isEmpty()) {
                    self->shared_->note("Bluetooth: paired with " + self->name_.toStdString());
                    self->open_controller(info);
                } else {
                    if (self->done_) return;
                    self->done_ = true;
                    self->shared_->set(Shared::State::Failed, self->name_.toStdString() + ": couldn't pair (" +
                                       error.toStdString() + "): pick it again in Preferences \u2192 Bluetooth\u2026");
                }
            });
            return;
        }
#endif
        open_controller(info);
    }

    void open_controller(const QBluetoothDeviceInfo& info) {
        if (controller_) return;
        controller_ = QLowEnergyController::createCentral(info, this);
        connect(controller_, &QLowEnergyController::connected, this, [this] {
            shared_->note("Bluetooth: connected to " + name_.toStdString());
            controller_->discoverServices();
        });
        connect(controller_, &QLowEnergyController::discoveryFinished, this, [this] { open_service(); });
        connect(controller_, &QLowEnergyController::disconnected, this, [this] { lost(); });
        connect(controller_, &QLowEnergyController::errorOccurred, this, [this](QLowEnergyController::Error error) {
            if (error == QLowEnergyController::AuthorizationError) failed("pair it in your Bluetooth settings first");
            else if (ready_) lost();
            else failed("can't connect (is it on and in range?)");
        });
        QTimer::singleShot(kConnectMs, this, [this] {
            if (!ready_ && !done_) failed("no answer (is it on and in range?)");
        });
        controller_->connectToDevice();
    }

    void open_service() {
        if (!controller_->services().contains(kService)) {
            failed("it has no serial service: is it a CardSpot bridge?");
            return;
        }
        service_ = controller_->createServiceObject(kService, this);
        connect(service_, &QLowEnergyService::stateChanged, this, [this](QLowEnergyService::ServiceState state) {
            if (state == QLowEnergyService::RemoteServiceDiscovered) subscribe();
        });
        connect(service_, &QLowEnergyService::characteristicChanged, this,
                [this](const QLowEnergyCharacteristic& c, const QByteArray& value) {
                    if (c.uuid() == kTx) shared_->arrived(value);
                });
        connect(service_, &QLowEnergyService::descriptorWritten, this, [this](const QLowEnergyDescriptor& d, const QByteArray&) {
            if (d.type() == QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration && !ready_) {
                ready_ = true;
                shared_->note("Bluetooth: " + name_.toStdString() + " is ready");
                shared_->set(Shared::State::Ready);
            }
        });
        connect(service_, &QLowEnergyService::characteristicWritten, this, [this](const QLowEnergyCharacteristic&, const QByteArray&) {
            confirmed_ = true;   // the link is paired and the bridge takes our writes: no need to wait for replies now
            waiting_ = false;
            flush();
        });
        connect(service_, &QLowEnergyService::errorOccurred, this, [this](QLowEnergyService::ServiceError error) {
            waiting_ = false;
            if (error == QLowEnergyService::CharacteristicWriteError && !confirmed_)
                failed("the bridge refused us: pair it in your Bluetooth settings (passkey 123456 unless changed)");
            else if (!ready_)
                failed("can't use its serial service");
        });
        service_->discoverDetails();
    }

    void subscribe() {
        rx_ = service_->characteristic(kRx);
        const QLowEnergyCharacteristic tx = service_->characteristic(kTx);
        const QLowEnergyDescriptor cccd = tx.descriptor(QBluetoothUuid::DescriptorType::ClientCharacteristicConfiguration);
        if (!rx_.isValid() || !tx.isValid() || !cccd.isValid()) {
            failed("its serial service is incomplete");
            return;
        }
        service_->writeDescriptor(cccd, QLowEnergyCharacteristic::CCCDEnableNotification);
    }

    // Writes what is waiting, in pieces that fit the link. The first goes with a reply, so that the system pairs
    // (and we learn whether the bridge takes our writes); the rest go without, which is much quicker.
    void flush() {
        if (!service_ || !rx_.isValid() || waiting_) return;
        const int mtu = controller_ ? controller_->mtu() : 23;
        const int piece = std::max(20, std::min(mtu - 3, 244));
        while (!out_.isEmpty()) {
            const QByteArray chunk = out_.left(piece);
            out_.remove(0, chunk.size());
            if (!confirmed_) {
                waiting_ = true;
                service_->writeCharacteristic(rx_, chunk, QLowEnergyService::WriteWithResponse);
                return;
            }
            service_->writeCharacteristic(rx_, chunk, QLowEnergyService::WriteWithoutResponse);
        }
    }

    void failed(const std::string& why) {
        if (done_) return;
        done_ = true;
        shared_->set(Shared::State::Failed, name_.toStdString() + ": " + (unpaired() ? kPairFirst : why));
    }

    // Linux: the bridge drops a link that isn't paired, and BlueZ doesn't always ask for the passkey by itself.
    bool unpaired() const {
#if defined(Q_OS_MACOS) || defined(Q_OS_IOS)
        return false;   // macOS asks for the passkey itself, and doesn't say whether a device is paired
#else
        const QBluetoothAddress address(id_);
        return !address.isNull() && QBluetoothLocalDevice().pairingStatus(address) == QBluetoothLocalDevice::Unpaired;
#endif
    }

    void lost() {
        if (done_) return;
        done_ = true;
        if (ready_) shared_->set(Shared::State::Lost, "Lost the link to " + name_.toStdString() + ": reconnecting");
        else shared_->set(Shared::State::Failed, name_.toStdString() + ": " + (unpaired() ? kPairFirst : "disconnected while connecting"));
    }

    QString id_;
    QString name_;
    QBluetoothDeviceDiscoveryAgent* agent_{nullptr};
    QLowEnergyController* controller_{nullptr};
    QLowEnergyService* service_{nullptr};
    QLowEnergyCharacteristic rx_;
    QByteArray out_;
    bool found_{false};
    bool ready_{false};
    bool done_{false};
    bool confirmed_{false};
    bool waiting_{false};
};

// For testing without a radio: CARDSPOT_FAKE_BLE names a pty (such as tools/test/fake_modem.py's) that stands in for
// the bridge, so the same buffers and threads carry the modem's traffic.
class PtyLink : public Link {
public:
    PtyLink(std::shared_ptr<Shared> shared, QString path) : Link(std::move(shared)), path_(std::move(path)) {}
    ~PtyLink() override {
        if (fd_ >= 0) ::close(fd_);
    }

    void start() override {
        fd_ = ::open(path_.toLocal8Bit().constData(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd_ < 0) {
            shared_->set(Shared::State::Failed, "Can't open the test link " + path_.toStdString());
            return;
        }
        termios t{};
        if (::tcgetattr(fd_, &t) == 0) {
            ::cfmakeraw(&t);
            ::tcsetattr(fd_, TCSANOW, &t);
        }
        notifier_ = new QSocketNotifier(fd_, QSocketNotifier::Read, this);
        connect(notifier_, &QSocketNotifier::activated, this, [this] {
            char buffer[512];
            const ssize_t n = ::read(fd_, buffer, sizeof(buffer));
            if (n > 0) shared_->arrived(QByteArray(buffer, int(n)));
            else if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
                notifier_->setEnabled(false);
                shared_->set(Shared::State::Lost, "Lost the test link: reconnecting");
            }
        });
        // Like the real link, the bridge is ready a little after we ask.
        QTimer::singleShot(200, this, [this] {
            shared_->note("Bluetooth: test link " + path_.toStdString() + " is ready");
            shared_->set(Shared::State::Ready);
        });
    }

    void send(const QByteArray& data) override {
        if (fd_ < 0) return;
        for (int pieces = 0; pieces < data.size(); pieces += 20) {   // in the same small pieces as the radio link
            const QByteArray chunk = data.mid(pieces, 20);
            if (::write(fd_, chunk.constData(), size_t(chunk.size())) < 0) break;
        }
    }

private:
    QString path_;
    int fd_{-1};
    QSocketNotifier* notifier_{nullptr};
};

// MMDVMHost's side: a modem port backed by a Link.
class Port : public IModemPort {
public:
    explicit Port(QString id) : id_(std::move(id)) {}
    ~Port() override { close(); }

    bool open() override {
        close();
        // MMDVMHost retries every few seconds; give the radio link (and any pairing in progress) time to settle.
        while (std::chrono::steady_clock::now() < next_try_ && !MMDVMHostStopRequested())
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        next_try_ = std::chrono::steady_clock::now() + kRetryGap;
        shared_ = std::make_shared<Shared>();
        QString name = device_name(id_);
        name_ = (name.isEmpty() ? id_ : name).toStdString();

        // Make the link on the GUI thread, then wait here (the host thread) until it is ready or has given up.
        auto shared = shared_;
        auto link = std::make_shared<QPointer<Link>>();
        link_ = link;
        const QString id = id_;
        QMetaObject::invokeMethod(qApp, [shared, link, id] {
            const QByteArray fake = qgetenv("CARDSPOT_FAKE_BLE");
            Link* made = fake.isEmpty() ? static_cast<Link*>(new BluetoothLink(shared, id))
                                        : static_cast<Link*>(new PtyLink(shared, QString::fromLocal8Bit(fake)));
            {
                std::lock_guard<std::mutex> lock(shared->mutex);
                if (shared->state == Shared::State::Closed) {   // closed before it got going
                    delete made;
                    return;
                }
                *link = made;
            }
            made->start();
        }, Qt::QueuedConnection);

        LogMessage("Bluetooth modem %s", name_.c_str());
        const auto deadline = std::chrono::steady_clock::now() + kOpenTimeout;
        Shared::State state;
        std::string problem;
        {
            std::unique_lock<std::mutex> lock(shared_->mutex);
            while (shared_->state == Shared::State::Opening && std::chrono::steady_clock::now() < deadline
                   && !MMDVMHostStopRequested()) {
                shared_->changed.wait_for(lock, std::chrono::milliseconds(250));
                if (!shared_->notes.empty()) {   // show progress (looking, pairing, connected) as it happens
                    lock.unlock();
                    write_notes();
                    lock.lock();
                }
            }
            state = shared_->state;
            problem = shared_->problem;
        }
        write_notes();
        if (state == Shared::State::Ready) {
            reported_ = false;
            return true;
        }
        if (state == Shared::State::Opening) problem = name_ + ": no answer (is it on and in range?)";
        LogError("Bluetooth: %s", problem.c_str());
        close();
        return false;
    }

    // Like MMDVMHost's serial port: 0 when nothing has arrived, otherwise all `length` bytes (waiting for the rest
    // of them), or -1 once when the link has gone.
    int read(unsigned char* buffer, unsigned int length) override {
        if (!shared_ || length == 0U) return 0;
        write_notes();
        std::unique_lock<std::mutex> lock(shared_->mutex);
        if (shared_->rx.empty()) return gone(lock) ? lost(lock) : 0;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        while (shared_->rx.size() < length && !gone(lock) && std::chrono::steady_clock::now() < deadline)
            shared_->changed.wait_until(lock, deadline);
        if (shared_->rx.size() < length) return lost(lock);
        std::copy_n(shared_->rx.begin(), length, buffer);
        shared_->rx.erase(shared_->rx.begin(), shared_->rx.begin() + length);
        return int(length);
    }

    int write(const unsigned char* buffer, unsigned int length) override {
        if (!shared_) return -1;
        {
            std::lock_guard<std::mutex> lock(shared_->mutex);
            if (shared_->state != Shared::State::Ready) return shared_->state == Shared::State::Opening ? 0 : int(length);
        }
        const QByteArray data(reinterpret_cast<const char*>(buffer), int(length));
        auto link = link_;
        QMetaObject::invokeMethod(qApp, [link, data] {
            if (link && *link) (*link)->send(data);
        }, Qt::QueuedConnection);
        return int(length);
    }

    void close() override {
        if (!shared_ || !qApp) return;
        {
            std::lock_guard<std::mutex> lock(shared_->mutex);
            shared_->state = Shared::State::Closed;
            shared_->changed.notify_all();
        }
        auto link = link_;
        QMetaObject::invokeMethod(qApp, [link] {
            if (link && *link) delete link->data();   // disconnects
        }, Qt::QueuedConnection);
        shared_.reset();
        link_.reset();
    }

#if defined(__APPLE__)
    int setNonblock(bool) override { return 0; }
#endif

private:
    bool gone(std::unique_lock<std::mutex>&) const {
        return shared_->state == Shared::State::Lost || shared_->state == Shared::State::Failed;
    }

    // The link has gone: say so once (the engine shows it), then read nothing until MMDVMHost reopens the port.
    int lost(std::unique_lock<std::mutex>& lock) {
        if (reported_) return 0;
        reported_ = true;
        const std::string problem = shared_->problem;
        lock.unlock();
        LogError("Bluetooth: %s", problem.c_str());
        return -1;
    }

    void write_notes() {
        std::vector<std::string> notes;
        {
            std::lock_guard<std::mutex> lock(shared_->mutex);
            notes.swap(shared_->notes);
        }
        for (const auto& note : notes) LogMessage("%s", note.c_str());
    }

    QString id_;
    std::string name_;
    std::shared_ptr<Shared> shared_;
    std::shared_ptr<QPointer<Link>> link_;
    bool reported_{false};
    std::chrono::steady_clock::time_point next_try_{};
};

// A QSettings per use: the host thread reads names too, and one QSettings must not be shared between threads.
std::unique_ptr<QSettings> store() {
    return std::make_unique<QSettings>();
}

} // namespace

void register_port() {
    hotspot::register_modem_port(kScheme, [](const std::string& rest) -> IModemPort* {
        return new Port(QString::fromStdString(rest));
    });
}

QList<QPair<QString, QString>> known_devices() {
    QList<QPair<QString, QString>> devices;
    auto settings = store();
    QSettings& s = *settings;
    const int count = s.beginReadArray(QStringLiteral("bluetooth"));
    for (int i = 0; i < count; ++i) {
        s.setArrayIndex(i);
        devices.append({s.value(QStringLiteral("id")).toString(), s.value(QStringLiteral("name")).toString()});
    }
    s.endArray();
    return devices;
}

QString device_name(const QString& id) {
    for (const auto& [known, name] : known_devices())
        if (known.compare(id, Qt::CaseInsensitive) == 0) return name;
    return {};
}

void remember(const QString& id, const QString& name) {
    auto devices = known_devices();
    devices.erase(std::remove_if(devices.begin(), devices.end(),
                                 [&](const auto& d) { return d.first.compare(id, Qt::CaseInsensitive) == 0; }),
                  devices.end());
    devices.prepend({id, name});
    auto settings = store();
    QSettings& s = *settings;
    s.beginWriteArray(QStringLiteral("bluetooth"), int(devices.size()));
    for (int i = 0; i < devices.size(); ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("id"), devices[i].first);
        s.setValue(QStringLiteral("name"), devices[i].second);
    }
    s.endArray();
    s.sync();
}

QString setting_for(const QString& id) {
    return QLatin1String(kScheme) + QLatin1Char(':') + id;
}

QString id_from_setting(const QString& setting) {
    const QString prefix = QLatin1String(kScheme) + QLatin1Char(':');
    return setting.startsWith(prefix) ? setting.mid(prefix.size()) : QString();
}

// ---- picking a bridge --------------------------------------------------------------------------------------------

ScanDialog::ScanDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Bluetooth Modem"));
    auto* layout = new QVBoxLayout(this);
#if defined(Q_OS_LINUX)
    auto* intro = new QLabel(tr("Turn on the hotspot and pick its bridge. The first time, CardSpot pairs with it "
                                "using passkey 123456, and asks for the passkey if the bridge wants another."), this);
#else
    auto* intro = new QLabel(tr("Turn on the hotspot and pick its bridge. The first time, your computer asks for "
                                "the bridge's passkey (123456 unless it has been changed)."), this);
#endif
    intro->setWordWrap(true);
    layout->addWidget(intro);

    list_ = new QListWidget(this);
    list_->setMinimumSize(360, 160);
    layout->addWidget(list_, 1);

    status_ = new QLabel(this);
    status_->setForegroundRole(QPalette::PlaceholderText);
    again_ = new QPushButton(tr("&Search Again"), this);
    auto* row = new QHBoxLayout;
    row->addWidget(status_, 1);
    row->addWidget(again_);
    layout->addLayout(row);

    buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons_->button(QDialogButtonBox::Ok)->setText(tr("Use"));
    buttons_->button(QDialogButtonBox::Ok)->setEnabled(false);
    layout->addWidget(buttons_);

    connect(buttons_, &QDialogButtonBox::accepted, this, &ScanDialog::use);
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(list_, &QListWidget::currentRowChanged, this,
            [this](int row) { buttons_->button(QDialogButtonBox::Ok)->setEnabled(row >= 0); });
    connect(list_, &QListWidget::itemDoubleClicked, this, &ScanDialog::use);
    connect(again_, &QPushButton::clicked, this, &ScanDialog::scan);

    agent_ = new QBluetoothDeviceDiscoveryAgent(this);
    agent_->setLowEnergyDiscoveryTimeout(8000);
    connect(agent_, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, &ScanDialog::add);
    connect(agent_, &QBluetoothDeviceDiscoveryAgent::deviceUpdated, this,
            [this](const QBluetoothDeviceInfo& info, QBluetoothDeviceInfo::Fields) { add(info); });
    connect(agent_, &QBluetoothDeviceDiscoveryAgent::finished, this, &ScanDialog::finished);
    connect(agent_, &QBluetoothDeviceDiscoveryAgent::canceled, this, &ScanDialog::finished);
    connect(agent_, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this, [this](QBluetoothDeviceDiscoveryAgent::Error error) {
        again_->setEnabled(true);
        switch (error) {
            case QBluetoothDeviceDiscoveryAgent::PoweredOffError: status_->setText(tr("Bluetooth is off.")); break;
            case QBluetoothDeviceDiscoveryAgent::MissingPermissionsError:
                status_->setText(tr("CardSpot isn't allowed to use Bluetooth: check your privacy settings."));
                break;
            default: status_->setText(agent_->errorString()); break;
        }
    });

    const QBluetoothLocalDevice local;
    if (!local.isValid()) {
        status_->setText(tr("This computer has no Bluetooth."));
        again_->setEnabled(false);
    } else {
        QTimer::singleShot(0, this, &ScanDialog::scan);
    }
}

void ScanDialog::scan() {
    list_->clear();
    again_->setEnabled(false);
    status_->setText(tr("Searching\u2026"));
    with_bluetooth_permission(this, [this](bool allowed) {
        if (allowed) {
            agent_->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
            return;
        }
        again_->setEnabled(true);
#if defined(Q_OS_MACOS)
        status_->setText(tr("CardSpot isn't allowed to use Bluetooth: turn it on in System Settings \u2192 "
                            "Privacy & Security \u2192 Bluetooth."));
#else
        status_->setText(tr("CardSpot isn't allowed to use Bluetooth."));
#endif
    });
}

void ScanDialog::add(const QBluetoothDeviceInfo& info) {
    if (!is_bridge(info)) return;
    const QString id = id_of(info);
    for (int i = 0; i < list_->count(); ++i)
        if (list_->item(i)->data(Qt::UserRole).toString() == id) return;
    const QString name = info.name().isEmpty() ? id : info.name();
    auto* item = new QListWidgetItem(name, list_);
#if !defined(Q_OS_MACOS) && !defined(Q_OS_IOS)
    item->setToolTip(id);
#endif
    item->setData(Qt::UserRole, id);
    item->setData(Qt::UserRole + 1, name);
    if (list_->currentRow() < 0) list_->setCurrentRow(0);
}

void ScanDialog::finished() {
    // What the agent knows by the end (names and services can arrive after a device is first reported).
    for (const auto& info : agent_->discoveredDevices()) add(info);
    again_->setEnabled(true);
    status_->setText(list_->count() == 0 ? tr("No bridges found. Is the hotspot on and close by?")
                     : list_->count() == 1 ? tr("Found 1 bridge.")
                                           : tr("Found %1 bridges.").arg(list_->count()));
}

// Linux: pair a bridge that isn't paired yet before taking it, so that starting the hotspot just works.
void ScanDialog::use() {
    if (list_->currentRow() < 0 || pairing_) return;
#if defined(Q_OS_LINUX)
    const QString id = selected_id();
    if (bluez::available() && !bluez::paired(id)) {
        pairing_ = true;
        agent_->stop();
        list_->setEnabled(false);
        again_->setEnabled(false);
        buttons_->button(QDialogButtonBox::Ok)->setEnabled(false);
        status_->setText(tr("Pairing with %1\u2026").arg(selected_name()));
        QPointer<ScanDialog> self(this);
        bluez::pair(id, selected_name(), this, [self](const QString& error) {
            if (!self) return;
            self->pairing_ = false;
            self->list_->setEnabled(true);
            self->again_->setEnabled(true);
            self->buttons_->button(QDialogButtonBox::Ok)->setEnabled(true);
            if (error.isEmpty()) {
                self->accept();
                return;
            }
            self->status_->setText(tr("Couldn't pair: %1.").arg(error));
        });
        return;
    }
#endif
    accept();
}

QString ScanDialog::selected_id() const {
    const auto* item = list_->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

QString ScanDialog::selected_name() const {
    const auto* item = list_->currentItem();
    return item ? item->data(Qt::UserRole + 1).toString() : QString();
}

} // namespace ble
