#include "phoneready.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QStringList>
#include <QTimer>

namespace
{
const QString service = QStringLiteral("org.kde.kmtpd5");

QDBusPendingCall readProperty(const QString &path, const QString &interface, const QString &name)
{
    auto message = QDBusMessage::createMethodCall(service, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    message << interface << name;
    return QDBusConnection::sessionBus().asyncCall(message);
}
}

PhoneReady::PhoneReady(const QString &udi, int tries, std::function<bool()> connected, std::function<void(bool)> done, QObject *parent)
    : QObject(parent)
    , m_udi(udi)
    , m_tries(tries)
    , m_connected(std::move(connected))
    , m_done(std::move(done))
{
    look();
}

void PhoneReady::look()
{
    if (!m_connected()) {
        deleteLater();
        return;
    }
    const auto message = QDBusMessage::createMethodCall(service, QStringLiteral("/modules/kmtpd"), QStringLiteral("org.kde.kmtp.Daemon"), QStringLiteral("listDevices"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QList<QDBusObjectPath>> reply = *watcher;
        QStringList paths;
        if (!reply.isError()) {
            const auto devices = reply.value();
            for (const QDBusObjectPath &path : devices) {
                paths.append(path.path());
            }
        }
        device(paths);
    });
}

void PhoneReady::device(const QStringList &paths)
{
    if (paths.isEmpty()) {
        again();
        return;
    }
    const QString path = paths.constFirst();
    auto *udi = new QDBusPendingCallWatcher(readProperty(path, QStringLiteral("org.kde.kmtp.Device"), QStringLiteral("udi")), this);
    connect(udi, &QDBusPendingCallWatcher::finished, this, [this, udi, path, paths] {
        udi->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *udi;
        if (reply.isError() || reply.value().variant().toString() != m_udi) {
            device(paths.mid(1));
            return;
        }
        // Asked of the storage itself: the device's listStorages also tells
        // kmtpd that its folders have been read again.
        auto *storage = new QDBusPendingCallWatcher(readProperty(path + QStringLiteral("/storage0"), QStringLiteral("org.kde.kmtp.Storage"), QStringLiteral("description")), this);
        connect(storage, &QDBusPendingCallWatcher::finished, this, [this, storage] {
            storage->deleteLater();
            if (storage->isError()) {
                again();
                return;
            }
            if (m_connected()) {
                m_done(true);
            }
            deleteLater();
        });
    });
}

void PhoneReady::again()
{
    if (--m_tries <= 0) {
        if (m_connected()) {
            m_done(false);
        }
        deleteLater();
        return;
    }
    QTimer::singleShot(intervalMs, this, &PhoneReady::look);
}
