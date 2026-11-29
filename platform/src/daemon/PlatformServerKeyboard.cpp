#include "PlatformServer.h"
#include "PlatformDbus.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QJsonArray>
#include <QMetaType>

namespace KosPlatform {

struct KeyboardLayoutEntry {
    QString shortName;
    QString displayName;
    QString longName;
};

} // namespace KosPlatform

Q_DECLARE_METATYPE(KosPlatform::KeyboardLayoutEntry)
Q_DECLARE_METATYPE(QList<KosPlatform::KeyboardLayoutEntry>)

namespace KosPlatform {
using namespace Detail;

QDBusArgument &operator<<(QDBusArgument &argument, const KeyboardLayoutEntry &entry)
{
    argument.beginStructure();
    argument << entry.shortName << entry.displayName << entry.longName;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, KeyboardLayoutEntry &entry)
{
    argument.beginStructure();
    argument >> entry.shortName >> entry.displayName >> entry.longName;
    argument.endStructure();
    return argument;
}

namespace {

inline constexpr auto kKeyboardService = "org.kde.keyboard";
inline constexpr auto kKeyboardPath = "/Layouts";
inline constexpr auto kKeyboardInterface = "org.kde.KeyboardLayouts";

QJsonObject buildKeyboardPayload(bool available, int activeIndex,
                                 const QList<KeyboardLayoutEntry> &entries)
{
    QJsonArray layouts;
    for (const KeyboardLayoutEntry &entry : entries) {
        layouts.append(QJsonObject{
            {QStringLiteral("shortName"), entry.shortName},
            {QStringLiteral("displayName"), entry.displayName},
            {QStringLiteral("longName"), entry.longName},
        });
    }
    return QJsonObject{
        {QStringLiteral("available"), available},
        {QStringLiteral("activeIndex"), activeIndex},
        {QStringLiteral("layouts"), layouts},
    };
}

QJsonObject readKeyboardLayoutState()
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    const QString service = QString::fromLatin1(kKeyboardService);
    if (!dbusServiceRegistered(bus, service))
        return buildKeyboardPayload(false, -1, {});

    QDBusInterface iface(service, QString::fromLatin1(kKeyboardPath),
                         QString::fromLatin1(kKeyboardInterface), bus);
    iface.setTimeout(kDbusCallTimeoutMs);
    if (!iface.isValid())
        return buildKeyboardPayload(false, -1, {});

    const QDBusReply<QList<KeyboardLayoutEntry>> layoutsReply =
        iface.call(QStringLiteral("getLayoutsList"));
    const QDBusReply<uint> indexReply =
        iface.call(QStringLiteral("getLayout"));
    if (!layoutsReply.isValid() || !indexReply.isValid())
        return buildKeyboardPayload(false, -1, {});

    const QList<KeyboardLayoutEntry> entries = layoutsReply.value();
    const uint rawIndex = indexReply.value();
    const int activeIndex = rawIndex < static_cast<uint>(entries.size())
        ? static_cast<int>(rawIndex) : -1;
    return buildKeyboardPayload(true, activeIndex, entries);
}

QJsonObject keyboardEventFromPayload(const QJsonObject &payload)
{
    QJsonObject event = payload;
    event.insert(QStringLiteral("type"), QStringLiteral("keyboard.layout.changed"));
    return event;
}

} // namespace

void PlatformServer::registerKeyboardMetaTypes()
{
    qDBusRegisterMetaType<KeyboardLayoutEntry>();
    qDBusRegisterMetaType<QList<KeyboardLayoutEntry>>();
}

void PlatformServer::watchKeyboardLayouts()
{
    if (m_keyboardLayoutsWatched)
        return;
    m_keyboardLayoutsWatched = true;
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString service = QString::fromLatin1(kKeyboardService);
    const QString path = QString::fromLatin1(kKeyboardPath);
    const QString interface = QString::fromLatin1(kKeyboardInterface);
    bus.connect(service, path, interface, QStringLiteral("layoutChanged"),
                this, SLOT(keyboardLayoutChanged(uint)));
    bus.connect(service, path, interface, QStringLiteral("layoutListChanged"),
                this, SLOT(keyboardLayoutListChanged()));
    if (!m_keyboardServiceWatcher) {
        m_keyboardServiceWatcher = new QDBusServiceWatcher(
            service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(m_keyboardServiceWatcher, &QDBusServiceWatcher::serviceOwnerChanged,
                this, &PlatformServer::keyboardServiceOwnerChanged);
    }
}

void PlatformServer::broadcastKeyboardState(const QJsonObject &state)
{
    m_latestKeyboardState = state;
    if (m_keyboardSubscribers.isEmpty())
        return;
    const QJsonObject event = keyboardEventFromPayload(state);
    const QSet<QLocalSocket *> subscribers = m_keyboardSubscribers;
    for (QLocalSocket *subscriber : subscribers)
        sendEvent(subscriber, event);
}

void PlatformServer::keyboardLayoutChanged(uint)
{
    if (m_keyboardSubscribers.isEmpty())
        return;
    broadcastKeyboardState(readKeyboardLayoutState());
}

void PlatformServer::keyboardLayoutListChanged()
{
    if (m_keyboardSubscribers.isEmpty())
        return;
    broadcastKeyboardState(readKeyboardLayoutState());
}

void PlatformServer::keyboardServiceOwnerChanged(const QString &, const QString &,
                                                 const QString &newOwner)
{
    if (m_keyboardSubscribers.isEmpty())
        return;
    if (newOwner.isEmpty()) {
        broadcastKeyboardState(buildKeyboardPayload(false, -1, {}));
        return;
    }
    broadcastKeyboardState(readKeyboardLayoutState());
}

bool PlatformServer::handleKeyboardOperation(QLocalSocket *socket, const QJsonObject &request)
{
    const QString op = operation(request);
    if (op == QStringLiteral("keyboard.layout.get")) {
        respond(socket, request, true, readKeyboardLayoutState());
        return true;
    }
    if (op == QStringLiteral("keyboard.layout.subscribe")) {
        m_keyboardSubscribers.insert(socket);
        watchKeyboardLayouts();
        respond(socket, request, true, QJsonObject{{QStringLiteral("subscribed"), true}});
        m_latestKeyboardState = readKeyboardLayoutState();
        sendEvent(socket, keyboardEventFromPayload(m_latestKeyboardState));
        return true;
    }
    if (op == QStringLiteral("keyboard.layout.next")) {
        const QDBusMessage msg = QDBusMessage::createMethodCall(
            QString::fromLatin1(kKeyboardService),
            QString::fromLatin1(kKeyboardPath),
            QString::fromLatin1(kKeyboardInterface),
            QStringLiteral("switchToNextLayout"));
        auto *watcher = new QDBusPendingCallWatcher(
            QDBusConnection::sessionBus().asyncCall(msg, kDbusCallTimeoutMs), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this,
                [this, guardedSocket = QPointer<QLocalSocket>(socket), request, watcher] {
            const QDBusMessage reply = watcher->reply();
            watcher->deleteLater();
            if (!guardedSocket)
                return;
            if (reply.type() == QDBusMessage::ErrorMessage) {
                respond(guardedSocket.data(), request, false, {},
                        QStringLiteral("keyboard-layout-unavailable"),
                        QStringLiteral("Keyboard layout service unavailable"), true);
                return;
            }
            respond(guardedSocket.data(), request, true,
                    QJsonObject{{QStringLiteral("accepted"), true}});
        });
        return true;
    }
    return false;
}

} // namespace KosPlatform
