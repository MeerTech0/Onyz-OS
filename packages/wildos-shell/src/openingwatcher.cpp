#include "openingwatcher.h"
#include "launchwatcher.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace
{
const QString service = QStringLiteral("org.kde.KWin");
const QString path = QStringLiteral("/org/wildos/Opening");
const QString interface = QStringLiteral("org.wildos.Opening");
}

OpeningWatcher::OpeningWatcher(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.connect(service, path, interface, QStringLiteral("WaitingChanged"), this, SLOT(refresh()));
    auto *owner = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(owner, &QDBusServiceWatcher::serviceOwnerChanged, this, &OpeningWatcher::refresh);
    // plasmashell can restart while an app is on its way.
    refresh();
}

QVariantList OpeningWatcher::parse(const QString &json)
{
    QVariantList out;
    const QJsonArray all = QJsonDocument::fromJson(json.toUtf8()).array();
    for (const QJsonValue &one : all) {
        const QString app = one[QLatin1String("app")].toString();
        const QString launch = one[QLatin1String("id")].toString();
        if (app.isEmpty() || launch.isEmpty()) {
            continue;
        }
        out.append(QVariantMap{
            {QStringLiteral("launch"), launch},
            {QStringLiteral("desktopId"), app.toLower()},
            {QStringLiteral("name"), one[QLatin1String("title")].toString()},
            {QStringLiteral("icon"), LaunchWatcher::iconOf(app)},
            {QStringLiteral("line"), one[QLatin1String("line")].toString()},
            {QStringLiteral("parked"), one[QLatin1String("parked")].toBool()},
        });
    }
    return out;
}

void OpeningWatcher::refresh()
{
    const int asked = ++m_asked;
    const QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, QStringLiteral("Waiting"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, asked] {
        watcher->deleteLater();
        if (asked != m_asked) {
            return;
        }
        const QDBusPendingReply<QString> reply = *watcher;
        const QVariantList now = reply.isError() ? QVariantList() : parse(reply.value());
        if (now != m_openings) {
            m_openings = now;
            Q_EMIT openingsChanged();
        }
    });
}

void OpeningWatcher::send(const QString &method, const QVariantList &arguments)
{
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, method);
    call.setArguments(arguments);
    QDBusConnection::sessionBus().asyncCall(call);
}

void OpeningWatcher::button(const QString &launch, const QRectF &rect)
{
    send(QStringLiteral("Button"), {launch, rect.x(), rect.y(), rect.width(), rect.height()});
}

void OpeningWatcher::raise(const QString &launch)
{
    send(QStringLiteral("Raise"), {launch});
}
