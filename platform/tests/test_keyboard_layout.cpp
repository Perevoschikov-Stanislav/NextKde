#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMetaType>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QThread>
#include <functional>
#include <stdexcept>

struct FakeLayoutNames {
    QString shortName;
    QString displayName;
    QString longName;
};

Q_DECLARE_METATYPE(FakeLayoutNames)
Q_DECLARE_METATYPE(QList<FakeLayoutNames>)

static QDBusArgument &operator<<(QDBusArgument &argument, const FakeLayoutNames &entry)
{
    argument.beginStructure();
    argument << entry.shortName << entry.displayName << entry.longName;
    argument.endStructure();
    return argument;
}

static const QDBusArgument &operator>>(const QDBusArgument &argument, FakeLayoutNames &entry)
{
    argument.beginStructure();
    argument >> entry.shortName >> entry.displayName >> entry.longName;
    argument.endStructure();
    return argument;
}

static void require(bool ok, const char *message)
{
    if (!ok)
        throw std::runtime_error(message);
}

static bool until(const std::function<bool()> &condition)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 6000) {
        if (condition())
            return true;
        QCoreApplication::processEvents();
        QThread::msleep(2);
    }
    return condition();
}

// Mirrors KWin's org.kde.KeyboardLayouts interface (a(sss) + uint signals) on a private bus.
class FakeKeyboardLayouts final : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KeyboardLayouts")

public:
    QList<FakeLayoutNames> layouts;
    uint active = 0;
    int switchCount = 0;
    bool failSwitch = false;

public slots:
    QList<FakeLayoutNames> getLayoutsList() const { return layouts; }
    uint getLayout() const { return active; }

    void switchToNextLayout()
    {
        ++switchCount;
        if (failSwitch) {
            sendErrorReply(QStringLiteral("org.freedesktop.DBus.Error.Failed"),
                           QStringLiteral("switch failed"));
            return;
        }
        if (layouts.isEmpty())
            return;
        active = (active + 1) % static_cast<uint>(layouts.size());
        emit layoutChanged(active);
    }

signals:
    void layoutChanged(uint index);
    void layoutListChanged();
};

struct ClientState {
    QLocalSocket socket;
    QByteArray buffer;
    QList<QJsonObject> messages;

    void drain()
    {
        while (socket.bytesAvailable() > 0 || socket.waitForReadyRead(10)) {
            buffer.append(socket.readAll());
            while (true) {
                const qsizetype nl = buffer.indexOf('\n');
                if (nl < 0)
                    break;
                const QByteArray line = buffer.left(nl).trimmed();
                buffer.remove(0, nl + 1);
                if (!line.isEmpty())
                    messages.append(QJsonDocument::fromJson(line).object());
            }
            if (socket.bytesAvailable() == 0)
                break;
        }
    }

    QJsonObject request(const QString &operation, const QJsonObject &payload = {})
    {
        static int serial = 0;
        const QString id = QString::number(++serial);
        socket.write(QJsonDocument(QJsonObject{
            {QStringLiteral("version"), 1},
            {QStringLiteral("requestId"), id},
            {QStringLiteral("operation"), operation},
            {QStringLiteral("payload"), payload},
        }).toJson(QJsonDocument::Compact) + '\n');
        socket.flush();

        QJsonObject reply;
        const bool found = until([&] {
            drain();
            for (qsizetype i = 0; i < messages.size(); ++i) {
                if (messages.at(i).value(QStringLiteral("requestId")).toString() == id) {
                    reply = messages.takeAt(i);
                    return true;
                }
            }
            return false;
        });
        require(found, "request timed out");
        return reply;
    }

    QJsonObject waitForEvent(const QString &eventName,
                             const std::function<bool(const QJsonObject &)> &predicate)
    {
        QJsonObject matched;
        const bool found = until([&] {
            drain();
            for (qsizetype i = 0; i < messages.size(); ++i) {
                const QJsonObject &msg = messages.at(i);
                if (msg.value(QStringLiteral("event")).toString() != eventName)
                    continue;
                const QJsonObject payload = msg.value(QStringLiteral("payload")).toObject();
                if (predicate(payload)) {
                    matched = payload;
                    messages.removeAt(i);
                    return true;
                }
            }
            return false;
        });
        require(found, "event timed out");
        return matched;
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    qDBusRegisterMetaType<FakeLayoutNames>();
    qDBusRegisterMetaType<QList<FakeLayoutNames>>();

    QProcess daemon;
    try {
        require(argc == 2, "expected daemon path");
        QTemporaryDir runtime("/tmp/kos-kbd-XXXXXX");
        require(runtime.isValid(), "temporary directory");
        const QString socketPath = runtime.path() + QStringLiteral("/platform.sock");

        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("KOS_PLATFORM_SOCKET"), socketPath);
        environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        daemon.setProcessEnvironment(environment);
        daemon.setProcessChannelMode(QProcess::MergedChannels);
        daemon.start(QString::fromLocal8Bit(argv[1]), {QStringLiteral("daemon")});
        require(until([&] { return QFileInfo::exists(socketPath); }), "daemon did not start");

        ClientState client, secondary;
        client.socket.connectToServer(socketPath);
        secondary.socket.connectToServer(socketPath);
        require(client.socket.waitForConnected() && secondary.socket.waitForConnected(), "socket connect");

        const QJsonObject ping = client.request(QStringLiteral("platform.ping"));
        require(ping.value(QStringLiteral("ok")).toBool(), "ping failed");
        const QJsonArray caps = ping.value(QStringLiteral("result")).toObject()
            .value(QStringLiteral("capabilities")).toArray();
        require(caps.contains(QStringLiteral("keyboard.layout")), "missing keyboard.layout capability");

        const QJsonObject getAbsent = client.request(QStringLiteral("keyboard.layout.get"));
        require(getAbsent.value(QStringLiteral("ok")).toBool(), "get failed when service absent");
        const QJsonObject absentResult = getAbsent.value(QStringLiteral("result")).toObject();
        require(!absentResult.value(QStringLiteral("available")).toBool(), "expected unavailable without org.kde.keyboard");
        require(absentResult.value(QStringLiteral("layouts")).toArray().isEmpty(), "expected empty layouts when absent");

        const QJsonObject nextAbsent = client.request(QStringLiteral("keyboard.layout.next"));
        require(!nextAbsent.value(QStringLiteral("ok")).toBool(), "next must fail without org.kde.keyboard");
        require(nextAbsent.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString()
                == QStringLiteral("keyboard-layout-unavailable"),
            "unexpected error code when service absent");

        const QJsonObject sub = client.request(QStringLiteral("keyboard.layout.subscribe"));
        require(sub.value(QStringLiteral("ok")).toBool(), "subscribe failed");
        client.waitForEvent(QStringLiteral("keyboard.layout.changed"), [](const QJsonObject &p) {
            return !p.value(QStringLiteral("available")).toBool();
        });

        auto bus = QDBusConnection::sessionBus();
        FakeKeyboardLayouts fake;
        fake.layouts = {
            {QStringLiteral("us"), QStringLiteral("US"), QStringLiteral("English (US)")},
            {QStringLiteral("ru"), QString(), QStringLiteral("Russian")},
        };
        fake.active = 0;
        require(bus.registerObject(QStringLiteral("/Layouts"), QStringLiteral("org.kde.KeyboardLayouts"),
                                   &fake, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals),
                "register fake object");
        require(bus.registerService(QStringLiteral("org.kde.keyboard")), "register fake service");

        const QJsonObject appeared = client.waitForEvent(QStringLiteral("keyboard.layout.changed"),
            [](const QJsonObject &p) {
                return p.value(QStringLiteral("available")).toBool()
                    && p.value(QStringLiteral("layouts")).toArray().size() == 2
                    && p.value(QStringLiteral("activeIndex")).toInt() == 0;
            });
        const QJsonArray appearedLayouts = appeared.value(QStringLiteral("layouts")).toArray();
        require(appearedLayouts.at(1).toObject().value(QStringLiteral("shortName")).toString() == QStringLiteral("ru"),
                "second layout shortName mismatch");
        require(appearedLayouts.at(1).toObject().value(QStringLiteral("longName")).toString() == QStringLiteral("Russian"),
                "second layout longName mismatch");

        const QJsonObject getPresent = client.request(QStringLiteral("keyboard.layout.get"));
        require(getPresent.value(QStringLiteral("ok")).toBool(), "get failed when service present");
        require(getPresent.value(QStringLiteral("result")).toObject().value(QStringLiteral("activeIndex")).toInt() == 0,
                "get activeIndex mismatch");

        const QJsonObject nextOk = client.request(QStringLiteral("keyboard.layout.next"));
        require(nextOk.value(QStringLiteral("ok")).toBool(), "next failed when service present");
        require(fake.switchCount == 1, "switchToNextLayout not invoked");
        client.waitForEvent(QStringLiteral("keyboard.layout.changed"), [](const QJsonObject &p) {
            return p.value(QStringLiteral("available")).toBool()
                && p.value(QStringLiteral("activeIndex")).toInt() == 1;
        });

        fake.failSwitch = true;
        const QJsonObject nextErr = client.request(QStringLiteral("keyboard.layout.next"));
        require(!nextErr.value(QStringLiteral("ok")).toBool(), "expected error when switchToNextLayout fails");
        fake.failSwitch = false;

        fake.layouts = {{QStringLiteral("us"), QString(), QStringLiteral("English (US)")}};
        fake.active = 0;
        emit fake.layoutListChanged();
        client.waitForEvent(QStringLiteral("keyboard.layout.changed"), [](const QJsonObject &p) {
            return p.value(QStringLiteral("available")).toBool()
                && p.value(QStringLiteral("layouts")).toArray().size() == 1;
        });

        client.socket.abort();
        QCoreApplication::processEvents();
        require(secondary.request(QStringLiteral("keyboard.layout.get")).value(QStringLiteral("ok")).toBool(),
                "daemon broken after subscriber disconnect");

        require(secondary.request(QStringLiteral("keyboard.layout.subscribe")).value(QStringLiteral("ok")).toBool(),
                "secondary subscribe failed");
        secondary.waitForEvent(QStringLiteral("keyboard.layout.changed"), [](const QJsonObject &p) {
            return p.value(QStringLiteral("available")).toBool()
                && p.value(QStringLiteral("layouts")).toArray().size() == 1;
        });

        bus.unregisterService(QStringLiteral("org.kde.keyboard"));
        secondary.waitForEvent(QStringLiteral("keyboard.layout.changed"), [](const QJsonObject &p) {
            return !p.value(QStringLiteral("available")).toBool()
                && p.value(QStringLiteral("layouts")).toArray().isEmpty();
        });

        daemon.terminate();
        require(daemon.waitForFinished(5000), "daemon did not stop cleanly");
        qInfo("Keyboard layout lifecycle tests passed");
    } catch (const std::exception &error) {
        qCritical("%s", error.what());
        daemon.kill();
        daemon.waitForFinished();
        qCritical().noquote() << daemon.readAll();
        return 1;
    }
    return 0;
}

#include "test_keyboard_layout.moc"
