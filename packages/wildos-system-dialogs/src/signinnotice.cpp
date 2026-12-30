#include "signinnotice.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>

namespace
{
const QString notifications = QStringLiteral("org.freedesktop.Notifications");
const QString notificationsPath = QStringLiteral("/org/freedesktop/Notifications");
const QString manager = QStringLiteral("org.freedesktop.NetworkManager");
const QString managerPath = QStringLiteral("/org/freedesktop/NetworkManager");
const QString properties = QStringLiteral("org.freedesktop.DBus.Properties");

// NM_CONNECTIVITY_PORTAL
constexpr uint portal = 2;
}

SignInNotice::SignInNotice(QObject *parent)
    : QObject(parent)
    , m_saidFile(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/wildos-sign-in-page-said"))
{
    // Kept for this session in case the service starts again.
    QFile file(m_saidFile);
    if (file.open(QIODevice::ReadOnly)) {
        m_said = QString::fromUtf8(file.readAll()).trimmed();
    }
    QDBusConnection session = QDBusConnection::sessionBus();
    session.connect(notifications, notificationsPath, notifications, QStringLiteral("ActivationToken"), this, SLOT(activationToken(uint, QString)));
    session.connect(notifications, notificationsPath, notifications, QStringLiteral("ActionInvoked"), this, SLOT(actionInvoked(uint, QString)));
    session.connect(notifications, notificationsPath, notifications, QStringLiteral("NotificationClosed"), this, SLOT(closed(uint, uint)));
    QDBusConnection::systemBus().connect(manager, managerPath, properties, QStringLiteral("PropertiesChanged"), this,
                                         SLOT(managerChanged(QString, QVariantMap, QStringList)));
    look();
}

void SignInNotice::managerChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    if (interface == manager && (changed.contains(QStringLiteral("Connectivity")) || changed.contains(QStringLiteral("ConnectivityCheckUri")))) {
        look();
    }
}

void SignInNotice::look()
{
    auto all = QDBusMessage::createMethodCall(manager, managerPath, properties, QStringLiteral("GetAll"));
    all << manager;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(all), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        const QVariantMap state = reply.isValid() ? reply.value() : QVariantMap();
        m_page = state.value(QStringLiteral("Connectivity")).toUInt() == portal ? state.value(QStringLiteral("ConnectivityCheckUri")).toString() : QString();
        if (m_page.isEmpty()) {
            close();
            return;
        }
        if (m_page == m_said || m_sending) {
            return;
        }
        m_said = m_page;
        m_sending = true;
        QFile file(m_saidFile);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(m_said.toUtf8());
        }
        auto name = QDBusMessage::createMethodCall(manager, state.value(QStringLiteral("PrimaryConnection")).value<QDBusObjectPath>().path(), properties,
                                                   QStringLiteral("Get"));
        name << QStringLiteral("org.freedesktop.NetworkManager.Connection.Active") << QStringLiteral("Id");
        auto *named = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(name), this);
        connect(named, &QDBusPendingCallWatcher::finished, this, [this, named] {
            named->deleteLater();
            const QDBusPendingReply<QDBusVariant> reply = *named;
            show(reply.isValid() ? reply.value().variant().toString() : QString());
        });
    });
}

void SignInNotice::show(const QString &network)
{
    auto message = QDBusMessage::createMethodCall(notifications, notificationsPath, notifications, QStringLiteral("Notify"));
    const QStringList actions{QStringLiteral("default"), tr("Open sign-in page"), QStringLiteral("open"), tr("Open sign-in page")};
    // Resident, or it would be off the screen in seconds while nothing works.
    const QVariantMap hints{{QStringLiteral("desktop-entry"), QStringLiteral("org.wildos.settings")}, {QStringLiteral("resident"), true}};
    const QString text = network.isEmpty() ? tr("The internet won't work until you sign in on its page.")
                                           : tr("The internet won't work on “%1” until you sign in on its page.").arg(network);
    message << QStringLiteral("Onyz OS") << m_id << QStringLiteral("network-wireless") << tr("This network needs you to sign in") << text.toHtmlEscaped()
            << actions << hints << int(0);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_sending = false;
        const QDBusPendingReply<uint> reply = *watcher;
        if (reply.isValid()) {
            m_id = reply.value();
        }
        // They may have signed in, or left, in the meantime.
        look();
    });
}

void SignInNotice::close()
{
    if (m_id == 0) {
        return;
    }
    auto message = QDBusMessage::createMethodCall(notifications, notificationsPath, notifications, QStringLiteral("CloseNotification"));
    message << m_id;
    QDBusConnection::sessionBus().asyncCall(message);
    m_id = 0;
}

void SignInNotice::activationToken(uint id, const QString &token)
{
    if (id != 0 && id == m_id) {
        m_token = token;
    }
}

void SignInNotice::actionInvoked(uint id, const QString &)
{
    if (id == 0 || id != m_id) {
        return;
    }
    if (!m_page.isEmpty()) {
        QProcess opener;
        opener.setProgram(QStringLiteral("xdg-open"));
        opener.setArguments({QStringLiteral("wildos-sign-in:")});
        // Lets a browser that is already open come to the front.
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        if (!m_token.isEmpty()) {
            environment.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), m_token);
        }
        opener.setProcessEnvironment(environment);
        opener.startDetached();
    }
    m_token.clear();
    close();
}

void SignInNotice::closed(uint id, uint)
{
    if (id == m_id) {
        m_id = 0;
    }
}
