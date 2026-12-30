#include "opening.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>

namespace
{
const QString service = QStringLiteral("org.kde.KWin");
const QString path = QStringLiteral("/org/wildos/Opening");
const QString interface = QStringLiteral("org.wildos.Opening");
const QString notifications = QStringLiteral("org.freedesktop.Notifications");
const QString notificationsPath = QStringLiteral("/org/freedesktop/Notifications");
// The app's window never waits longer than this on KWin's answer.
constexpr int openWaitMs = 300;

QByteArray picture(const QIcon &icon)
{
    // Twice the size it is drawn at, for a screen at 200%.
    QPixmap pixmap = icon.pixmap(QSize(256, 256), 1.0);
    if (pixmap.isNull()) {
        pixmap = QIcon::fromTheme(QStringLiteral("application-x-executable")).pixmap(QSize(256, 256), 1.0);
    }
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    pixmap.save(&buffer, "PNG");
    return png;
}
}

Opening::Opening(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(service, path, interface, QStringLiteral("Action"), this, SLOT(pressed(QString, QString)));
    bus.connect(notifications, notificationsPath, notifications, QStringLiteral("ActionInvoked"), this, SLOT(notificationPressed(uint, QString)));
}

// One name for every wildos-rdp in the session: the action comes back to
// all of them.
QString Opening::idOf(quint32 token) const
{
    return QStringLiteral("rdp-%1-%2").arg(QCoreApplication::applicationPid()).arg(token);
}

void Opening::send(const QString &method, const QList<QVariant> &arguments, const std::function<void(bool)> &done, int timeout)
{
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, method);
    call.setArguments(arguments);
    const QDBusPendingCall pending = QDBusConnection::sessionBus().asyncCall(call, timeout);
    if (!done) {
        return;
    }
    if (pending.isFinished()) {
        // With no session bus the call is over at once and the watcher never
        // says so, which would keep the app's window hidden.
        QMetaObject::invokeMethod(this, [done, ok = !pending.isError()] { done(ok); }, Qt::QueuedConnection);
        return;
    }
    auto *watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, done] {
        watcher->deleteLater();
        done(!watcher->isError());
    });
}

QString Opening::json(const Item &item) const
{
    QJsonArray buttons;
    for (const Button &b : item.state.buttons) {
        buttons.append(QJsonObject{{QStringLiteral("id"), b.id}, {QStringLiteral("text"), b.text}});
    }
    const QJsonObject out{{QStringLiteral("app"), item.appId},
                          {QStringLiteral("title"), item.title},
                          {QStringLiteral("line"), item.state.line},
                          {QStringLiteral("detail"), item.state.detail},
                          {QStringLiteral("words"), item.state.words},
                          {QStringLiteral("ring"), item.state.ring},
                          {QStringLiteral("escape"), item.state.escape},
                          {QStringLiteral("buttons"), buttons}};
    return QString::fromUtf8(QJsonDocument(out).toJson(QJsonDocument::Compact));
}

void Opening::show(quint32 token, const QString &appId, const QString &title, const QIcon &icon, const State &state)
{
    Item item;
    item.appId = appId;
    item.title = title;
    item.icon = icon;
    item.state = state;
    m_items.insert(token, item);
    send(QStringLiteral("Show"), {idOf(token), json(item), picture(icon)}, [this, token](bool ok) {
        const auto it = m_items.find(token);
        if (ok || it == m_items.end()) {
            return;
        }
        qInfo("wildos-rdp: KWin has no opening screen; apps open without one");
        it->alone = true;
        notify(token);
    });
}

void Opening::update(quint32 token, const State &state)
{
    const auto it = m_items.find(token);
    if (it == m_items.end() || it->state == state) {
        return;
    }
    it->state = state;
    if (it->alone) {
        notify(token);
        return;
    }
    send(QStringLiteral("Update"), {idOf(token), json(*it)});
}

void Opening::open(quint32 token, const std::function<void()> &then)
{
    const auto it = m_items.find(token);
    if (it == m_items.end()) {
        then();
        return;
    }
    if (it->alone) {
        withdraw(*it);
        then();
        return;
    }
    send(QStringLiteral("Open"), {idOf(token), uint(QCoreApplication::applicationPid())}, [then](bool) { then(); }, openWaitMs);
}

void Opening::finish(quint32 token, bool back)
{
    const auto it = m_items.find(token);
    if (it == m_items.end()) {
        return;
    }
    Item item = *it;
    m_items.erase(it);
    if (item.alone) {
        withdraw(item);
        return;
    }
    send(QStringLiteral("Finish"), {idOf(token), back ? QStringLiteral("back") : QStringLiteral("fade")});
}

void Opening::pressed(const QString &id, const QString &action)
{
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it) {
        if (idOf(it.key()) == id) {
            Q_EMIT this->action(it.key(), action);
            return;
        }
    }
}

// Only what needs the person: an app that didn't open, or a question.
void Opening::notify(quint32 token)
{
    Item &item = m_items[token];
    if (item.state.ring) {
        withdraw(item);
        return;
    }
    QStringList actions;
    for (const Button &b : item.state.buttons) {
        actions << b.id << b.text;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(notifications, notificationsPath, notifications, QStringLiteral("Notify"));
    call << item.title << item.notification << item.icon.name() << item.state.line << item.state.detail << actions
         << QVariantMap{{QStringLiteral("desktop-entry"), item.appId}} << 0;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, token] {
        watcher->deleteLater();
        const QDBusPendingReply<uint> reply = *watcher;
        if (const auto it = m_items.find(token); it != m_items.end() && !reply.isError()) {
            it->notification = reply.value();
        }
    });
}

void Opening::withdraw(Item &item)
{
    if (const uint n = std::exchange(item.notification, 0)) {
        QDBusMessage call = QDBusMessage::createMethodCall(notifications, notificationsPath, notifications, QStringLiteral("CloseNotification"));
        call << n;
        QDBusConnection::sessionBus().asyncCall(call);
    }
}

void Opening::notificationPressed(uint notification, const QString &action)
{
    for (auto it = m_items.cbegin(); it != m_items.cend(); ++it) {
        if (it->notification && it->notification == notification) {
            Q_EMIT this->action(it.key(), action);
            return;
        }
    }
}
