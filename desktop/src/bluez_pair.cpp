// CardSpot desktop: pairing the Bluetooth bridge on Linux through BlueZ's D-Bus API (see bluez_pair.h).
//
// BlueZ asks the pairing agent of whoever called Device1.Pair() for the passkey, so registering our own agent (as a
// keyboard: the bridge shows or knows the passkey, we type it) keeps the desktop's agent out of it.
#include "bluez_pair.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QInputDialog>
#include <QLoggingCategory>
#include <QPointer>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <QWidget>

#include <vector>

Q_DECLARE_LOGGING_CATEGORY(lcBle)

namespace bluez {
namespace {

const QString kBlueZ = QStringLiteral("org.bluez");
const QString kDevice1 = QStringLiteral("org.bluez.Device1");
const QString kProperties = QStringLiteral("org.freedesktop.DBus.Properties");
const QString kAgentPath = QStringLiteral("/io/github/mrjoshmurray/cardspot/agent");
const QString kDefaultPasskey = QStringLiteral("123456");
constexpr int kPairMs = 60000;   // BlueZ gives up sooner; this only stops us waiting for ever
constexpr int kRetryMs = 1500;   // before asking for the passkey after the bridge refused one

// The system bus, or for testing against a stand-in BlueZ, the session bus (CARDSPOT_BLUEZ_BUS=session).
QDBusConnection bus() {
    return qEnvironmentVariable("CARDSPOT_BLUEZ_BUS") == QLatin1String("session") ? QDBusConnection::sessionBus()
                                                                                    : QDBusConnection::systemBus();
}

QString remembered_passkey() {
    return QSettings().value(QStringLiteral("bluetooth_passkey"), kDefaultPasskey).toString();
}

void remember_passkey(const QString& passkey) {
    QSettings().setValue(QStringLiteral("bluetooth_passkey"), passkey);
}

QVariant property(const QString& path, const QString& name) {
    QDBusMessage get = QDBusMessage::createMethodCall(kBlueZ, path, kProperties, QStringLiteral("Get"));
    get << kDevice1 << name;
    const QDBusMessage reply = bus().call(get, QDBus::Block, 3000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) return {};
    return reply.arguments().first().value<QDBusVariant>().variant();
}

// BlueZ's object for the device: /org/bluez/hciN/dev_AA_BB_CC_DD_EE_FF, on whichever adapter has seen it.
QString device_path(const QString& address) {
    const QString leaf = QStringLiteral("/dev_") + address.toUpper().replace(QLatin1Char(':'), QLatin1Char('_'));
    for (int adapter = 0; adapter < 8; ++adapter) {
        const QString path = QStringLiteral("/org/bluez/hci%1").arg(adapter) + leaf;
        if (property(path, QStringLiteral("Address")).isValid()) return path;
    }
    return {};
}

QString describe(const QDBusError& error) {
    const QString name = error.name();
    if (name.endsWith(QLatin1String(".AuthenticationFailed")) || name.endsWith(QLatin1String(".AuthenticationRejected")))
        return QCoreApplication::translate("bluez", "the bridge refused the passkey");
    if (name.endsWith(QLatin1String(".AuthenticationCanceled")))
        return QCoreApplication::translate("bluez", "pairing was cancelled");
    if (name.endsWith(QLatin1String(".AuthenticationTimeout")) || error.type() == QDBusError::NoReply ||
        error.message().contains(QLatin1String("Timeout")))
        return QCoreApplication::translate("bluez", "the bridge didn't answer in time (is it on and close by?)");
    if (name.endsWith(QLatin1String(".ConnectionAttemptFailed")) || name.endsWith(QLatin1String(".Failed")))
        return QCoreApplication::translate("bluez", "couldn't reach the bridge (is it on and close by?)");
    if (name.endsWith(QLatin1String(".InProgress")))
        return QCoreApplication::translate("bluez", "still trying from last time: wait a minute and try again");
    return error.message().isEmpty() ? name : error.message();
}

bool passkey_refused(const QDBusError& error) {
    return error.name().endsWith(QLatin1String(".AuthenticationFailed")) ||
           error.name().endsWith(QLatin1String(".AuthenticationRejected"));
}

class Pairing;

// The agent BlueZ asks for the passkey while one of our Pair() calls runs.
class Agent : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")

public:
    static Agent* get();
    Pairing* current{nullptr};

public slots:
    void Release() {}
    QString RequestPinCode(const QDBusObjectPath&) {
        sendErrorReply(QStringLiteral("org.bluez.Error.Rejected"), QStringLiteral("CardSpot only pairs with a passkey"));
        return {};
    }
    void DisplayPinCode(const QDBusObjectPath&, const QString&) {}
    uint RequestPasskey(const QDBusObjectPath& device);
    void DisplayPasskey(const QDBusObjectPath&, uint, ushort) {}
    void RequestConfirmation(const QDBusObjectPath&, uint) {}   // numeric comparison: the bridge has no buttons, so yes
    void RequestAuthorization(const QDBusObjectPath&) {}
    void AuthorizeService(const QDBusObjectPath&, const QString&) {}
    void Cancel();

private:
    bool registered_{false};
    friend bool register_agent();
};

bool register_agent() {
    Agent* agent = Agent::get();
    if (agent->registered_) return true;
    QDBusConnection b = bus();
    if (!b.registerObject(kAgentPath, agent, QDBusConnection::ExportAllSlots)) {
        qCWarning(lcBle) << "can't put the pairing agent on D-Bus:" << b.lastError().message();
        return false;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(kBlueZ, QStringLiteral("/org/bluez"),
                                                       QStringLiteral("org.bluez.AgentManager1"), QStringLiteral("RegisterAgent"));
    call << QVariant::fromValue(QDBusObjectPath(kAgentPath)) << QStringLiteral("KeyboardOnly");
    const QDBusMessage reply = b.call(call, QDBus::Block, 3000);
    if (reply.type() == QDBusMessage::ErrorMessage && !reply.errorName().endsWith(QLatin1String(".AlreadyExists"))) {
        qCWarning(lcBle) << "BlueZ refused the pairing agent:" << reply.errorName() << reply.errorMessage();
        b.unregisterObject(kAgentPath);
        return false;
    }
    agent->registered_ = true;
    return true;
}

// One pairing, from the first Pair() to trusting the device. Deletes itself when done.
class Pairing : public QObject {
public:
    Pairing(QString path, QString name, QWidget* parent, std::function<void(const QString&)> done)
        : QObject(qApp), path_(std::move(path)), name_(std::move(name)), parent_(parent), may_ask_(parent != nullptr),
          done_(std::move(done)) {}

    void start() { attempt(remembered_passkey()); }

    const QString& path() const { return path_; }

    // Someone else wants the same device paired (the picker while the hotspot is already trying): wait for this
    // pairing, and let the picker's window ask for a passkey if one is needed.
    void join(QWidget* parent, std::function<void(const QString&)> done) {
        if (parent && !parent_) {
            parent_ = parent;
            may_ask_ = true;
        }
        also_.push_back(std::move(done));
    }

    // From the agent, during Pair(): answer now if we have a passkey to try, otherwise ask.
    void request_passkey(const QDBusMessage& request) {
        if (!passkey_.isEmpty()) {
            tried_ = passkey_;
            bus().send(request.createReply(QVariant::fromValue(uint(passkey_.toUInt()))));
            return;
        }
        ask(request);
    }

    void cancel_prompt() {
        if (prompt_) prompt_->reject();
    }

private:
    void attempt(const QString& passkey) {
        passkey_ = passkey;   // empty: ask when BlueZ wants it
        Agent::get()->current = this;
        qCDebug(lcBle) << "pairing" << path_ << (passkey.isEmpty() ? "(will ask)" : "(remembered passkey)");
        const QDBusMessage pair = QDBusMessage::createMethodCall(kBlueZ, path_, kDevice1, QStringLiteral("Pair"));
        auto* watcher = new QDBusPendingCallWatcher(bus().asyncCall(pair, kPairMs), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
            w->deleteLater();
            const QDBusPendingReply<> reply = *w;
            if (!reply.isError() || reply.error().name().endsWith(QLatin1String(".AlreadyExists"))) {
                if (!tried_.isEmpty()) remember_passkey(tried_);
                trust();
                return;
            }
            qCDebug(lcBle) << "pairing failed:" << reply.error().name() << reply.error().message();
            if (passkey_refused(reply.error()) && !passkey_.isEmpty() && may_ask_ && parent_) {
                QTimer::singleShot(kRetryMs, this, [this] { attempt(QString()); });   // that passkey was wrong: ask
                return;
            }
            if (!reply.error().name().endsWith(QLatin1String(".InProgress"))) cancel_pairing();
            finish(describe(reply.error()));
        });
    }

    // After a timeout BlueZ can carry on trying for a while, answering every new Pair() with InProgress: stop it.
    void cancel_pairing() {
        const QDBusMessage cancel = QDBusMessage::createMethodCall(kBlueZ, path_, kDevice1, QStringLiteral("CancelPairing"));
        bus().asyncCall(cancel, 3000);
    }

    void ask(const QDBusMessage& request) {
        if (!may_ask_ || !parent_) {
            bus().send(request.createErrorReply(QStringLiteral("org.bluez.Error.Canceled"), QStringLiteral("no passkey")));
            return;
        }
        auto* dialog = new QInputDialog(parent_);
        prompt_ = dialog;
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(QCoreApplication::translate("bluez", "Bluetooth Passkey"));
        dialog->setLabelText(QCoreApplication::translate("bluez",
            "%1 didn't take passkey %2.\nType its passkey (six digits, shown on the hotspot's display if it uses a "
            "random one):").arg(name_, tried_.isEmpty() ? remembered_passkey() : tried_));
        dialog->setTextValue(QString());
        dialog->setInputMethodHints(Qt::ImhDigitsOnly);
        connect(dialog, &QInputDialog::textValueSelected, this, [this, request](const QString& text) {
            const QString digits = text.trimmed();
            static const QRegularExpression six(QStringLiteral("^\\d{1,6}$"));
            if (!six.match(digits).hasMatch()) {
                bus().send(request.createErrorReply(QStringLiteral("org.bluez.Error.Rejected"), QStringLiteral("not a passkey")));
                return;
            }
            tried_ = digits;
            bus().send(request.createReply(QVariant::fromValue(uint(digits.toUInt()))));
        });
        connect(dialog, &QDialog::rejected, this, [request] {
            bus().send(request.createErrorReply(QStringLiteral("org.bluez.Error.Canceled"), QStringLiteral("cancelled")));
        });
        dialog->open();
    }

    // So BlueZ lets the bridge back in by itself later.
    void trust() {
        QDBusMessage set = QDBusMessage::createMethodCall(kBlueZ, path_, kProperties, QStringLiteral("Set"));
        set << kDevice1 << QStringLiteral("Trusted") << QVariant::fromValue(QDBusVariant(true));
        auto* watcher = new QDBusPendingCallWatcher(bus().asyncCall(set, 5000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
            w->deleteLater();
            const QDBusPendingReply<> reply = *w;
            if (reply.isError()) qCWarning(lcBle) << "couldn't trust" << path_ << reply.error().message();
            finish(QString());
        });
    }

    void finish(const QString& error) {
        if (Agent::get()->current == this) Agent::get()->current = nullptr;
        if (prompt_) prompt_->close();
        auto done = std::move(done_);
        auto also = std::move(also_);
        deleteLater();
        if (done) done(error);
        for (auto& more : also)
            if (more) more(error);
    }

    QString path_;
    QString name_;
    QPointer<QWidget> parent_;
    bool may_ask_;
    std::function<void(const QString&)> done_;
    std::vector<std::function<void(const QString&)>> also_;
    QString passkey_;   // to answer with, if any
    QString tried_;     // the last one given to BlueZ
    QPointer<QInputDialog> prompt_;
};

Agent* Agent::get() {
    static Agent* agent = new Agent;
    return agent;
}

uint Agent::RequestPasskey(const QDBusObjectPath& device) {
    if (!current) {
        sendErrorReply(QStringLiteral("org.bluez.Error.Rejected"), QStringLiteral("CardSpot isn't pairing anything"));
        return 0;
    }
    qCDebug(lcBle) << "passkey wanted for" << device.path();
    setDelayedReply(true);
    current->request_passkey(message());
    return 0;
}

void Agent::Cancel() {
    if (current) current->cancel_prompt();
}

} // namespace

bool available() {
    const QDBusConnection b = bus();
    return b.isConnected() && b.interface() && b.interface()->isServiceRegistered(kBlueZ);
}

bool paired(const QString& address) {
    const QString path = device_path(address);
    return !path.isEmpty() && property(path, QStringLiteral("Paired")).toBool();
}

void pair(const QString& address, const QString& name, QWidget* parent, std::function<void(const QString&)> done) {
    const QString path = device_path(address);
    if (path.isEmpty()) {
        done(QCoreApplication::translate("bluez", "Bluetooth hasn't seen it yet (is it on and close by?)"));
        return;
    }
    if (!register_agent()) {
        done(QCoreApplication::translate("bluez", "Bluetooth wouldn't let CardSpot pair"));
        return;
    }
    if (Pairing* running = Agent::get()->current) {
        if (running->path() == path) running->join(parent, std::move(done));
        else done(QCoreApplication::translate("bluez", "already pairing with another device"));
        return;
    }
    (new Pairing(path, name, parent, std::move(done)))->start();
}

} // namespace bluez

#include "bluez_pair.moc"
