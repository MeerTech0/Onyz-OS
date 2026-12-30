#include "notificationsenders.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QLibrary>
#include <QMetaMethod>

namespace
{
// Looked up in the library plasmashell already has loaded, not linked. If a
// Plasma update changes them, this stops knowing about senders and the
// taskbar still starts.
struct Library {
    using Self = QObject &(*)();
    using Id = uint (*)(const void *);
    using Service = QString (*)(const void *);
    Self self = nullptr;
    Id id = nullptr;
    Service service = nullptr;

    Library()
    {
        QLibrary library(QStringLiteral("notificationmanager"), 1);
        self = reinterpret_cast<Self>(library.resolve("_ZN19NotificationManager6Server4selfEv"));
        id = reinterpret_cast<Id>(library.resolve("_ZNK19NotificationManager12Notification2idEv"));
        service = reinterpret_cast<Service>(library.resolve("_ZNK19NotificationManager12Notification11dBusServiceEv"));
    }
    bool ok() const
    {
        return self && id && service;
    }
};

const Library &library()
{
    static const Library found;
    return found;
}
}

// Takes the server's signals without its headers: their arguments arrive as
// pointers, and only the library's own functions look inside them.
class NotificationListener : public QObject
{
public:
    explicit NotificationListener(NotificationSenders *senders)
        : QObject(senders)
        , m_senders(senders)
    {
        QObject *server = &library().self();
        listen(server, "notificationAdded(NotificationManager::Notification)", Added);
        listen(server, "notificationReplaced(uint,NotificationManager::Notification)", Replaced);
        listen(server, "notificationRemoved(uint,NotificationManager::Server::CloseReason)", Removed);
    }

    int qt_metacall(QMetaObject::Call call, int index, void **arguments) override
    {
        index = QObject::qt_metacall(call, index, arguments);
        if (index < 0 || call != QMetaObject::InvokeMetaMethod) {
            return index;
        }
        if (index == Removed) {
            m_senders->removed(*static_cast<uint *>(arguments[1]));
        } else {
            const void *notification = arguments[index == Added ? 1 : 2];
            m_senders->sent(library().id(notification), library().service(notification));
        }
        return -1;
    }

private:
    enum Slot {
        Added,
        Replaced,
        Removed,
    };

    void listen(QObject *server, const char *signature, Slot slot)
    {
        const QMetaObject *meta = server->metaObject();
        int index = meta->indexOfSignal(signature);
        // Removed's second type may be written without its namespace.
        const QByteArray name = QByteArray(signature).left(QByteArray(signature).indexOf('('));
        for (int i = meta->methodOffset(); index < 0 && i < meta->methodCount(); ++i) {
            if (meta->method(i).methodType() == QMetaMethod::Signal && meta->method(i).name() == name) {
                index = i;
            }
        }
        if (index >= 0) {
            QMetaObject::connect(server, index, this, QObject::staticMetaObject.methodCount() + slot, Qt::DirectConnection);
        }
    }

    NotificationSenders *m_senders;
};

NotificationSenders::NotificationSenders(QObject *parent)
    : QObject(parent)
    , m_watcher(new QDBusServiceWatcher(this))
{
    m_watcher->setConnection(QDBusConnection::sessionBus());
    m_watcher->setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &service) {
        m_watcher->removeWatchedService(service);
        const QList<uint> ids = m_senders.keys(service);
        for (uint id : ids) {
            m_senders[id].clear();
        }
        for (uint id : ids) {
            Q_EMIT gone(id);
        }
    });
    if (library().ok()) {
        new NotificationListener(this);
    }
}

bool NotificationSenders::isGone(uint id) const
{
    const auto sender = m_senders.constFind(id);
    return sender != m_senders.cend() && sender->isEmpty();
}

void NotificationSenders::sent(uint id, const QString &service)
{
    if (service.isEmpty()) {
        return;
    }
    removed(id);
    m_senders.insert(id, service);
    if (!m_watcher->watchedServices().contains(service)) {
        m_watcher->addWatchedService(service);
    }
    // It can have left before the watch began, as a script that sends one
    // and ends does.
    QDBusPendingCall call = QDBusConnection::sessionBus().interface()->asyncCall(QStringLiteral("NameHasOwner"), service);
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, id, service](QDBusPendingCallWatcher *done) {
        done->deleteLater();
        const QDBusPendingReply<bool> owned = *done;
        if (owned.isValid() && !owned.value() && m_senders.value(id) == service) {
            m_senders[id].clear();
            Q_EMIT gone(id);
        }
    });
}

void NotificationSenders::removed(uint id)
{
    const QString service = m_senders.take(id);
    if (!service.isEmpty() && m_senders.key(service, 0) == 0) {
        m_watcher->removeWatchedService(service);
    }
}
