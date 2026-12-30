#include "mobilehotspot.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace
{
const QString service = QStringLiteral("org.wildos.Network");
const QString path = QStringLiteral("/org/wildos/Hotspot");
const QString interface = QStringLiteral("org.wildos.Hotspot");

QDBusPendingCallWatcher *send(QObject *parent, const QString &method, const QVariantList &arguments = {})
{
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, method);
    call.setArguments(arguments);
    return new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), parent);
}
}

MobileHotspot::MobileHotspot(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(service, path, interface, QStringLiteral("Changed"), this, SLOT(take(QString)));
    auto watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &MobileHotspot::ask);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        m_status.clear();
        Q_EMIT changed();
    });
    ask();
}

void MobileHotspot::ask()
{
    connect(send(this, QStringLiteral("Status")), &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QString> reply = *w;
        if (!reply.isError()) {
            take(reply.value());
        }
    });
}

void MobileHotspot::take(const QString &status)
{
    const QVariantMap now = QJsonDocument::fromJson(status.toUtf8()).object().toVariantMap();
    if (now == m_status) {
        return;
    }
    const QString before = name();
    m_status = now;
    Q_EMIT changed();
    if (name() != before) {
        Q_EMIT passwordChanged();
    }
}

bool MobileHotspot::on() const
{
    const QString state = text("state");
    return state == QLatin1String("on") || state == QLatin1String("starting");
}

bool MobileHotspot::changing() const
{
    const QString state = text("state");
    return state == QLatin1String("starting") || state == QLatin1String("stopping");
}

QString MobileHotspot::reasonText() const
{
    const QString why = reason();
    if (why == QLatin1String("no-wifi")) {
        return tr("This PC has no Wi-Fi card, so it can't make a hotspot.");
    }
    if (why == QLatin1String("no-ap")) {
        return tr("This PC's Wi-Fi card can join networks but can't make a hotspot.");
    }
    if (why == QLatin1String("wifi-off")) {
        return tr("Turn on Wi-Fi first. The hotspot uses it.");
    }
    if (why == QLatin1String("no-internet")) {
        return tr("This PC isn't connected to anything yet, so there is no internet to share.");
    }
    if (why == QLatin1String("own-wifi")) {
        return tr("This Wi-Fi card can't share the Wi-Fi network it is connected to. Connect this PC with a network cable or a phone's USB cable, then turn the hotspot on.");
    }
    return {};
}

QString MobileHotspot::statusText() const
{
    const QString state = text("state");
    if (state == QLatin1String("starting")) {
        return tr("Turning on");
    }
    if (state == QLatin1String("stopping")) {
        return tr("Turning off");
    }
    if (state == QLatin1String("on")) {
        const int count = clients();
        return count < 0 ? tr("On") : count == 0 ? tr("On, no devices connected") : count == 1 ? tr("On, 1 device connected") : tr("On, %n devices connected", "", count);
    }
    const QString ended = text("ended");
    if (ended == QLatin1String("idle")) {
        return tr("Off. It turned itself off because no devices were connected.");
    }
    if (ended == QLatin1String("failed")) {
        return tr("The hotspot didn't start. Try again, or choose another band.");
    }
    if (ended == QLatin1String("stopped")) {
        return tr("Off. Wi-Fi was turned off, used for something else, or the PC went to sleep.");
    }
    return tr("Off");
}

QString MobileHotspot::joinCode() const
{
    if (m_password.isEmpty()) {
        return {};
    }
    const auto escaped = [](const QString &value) {
        QString out;
        for (const QChar c : value) {
            if (QStringLiteral("\\;,:\"").contains(c)) {
                out += QLatin1Char('\\');
            }
            out += c;
        }
        return out;
    };
    return QStringLiteral("WIFI:T:WPA;S:%1;P:%2;;").arg(escaped(name()), escaped(m_password));
}

void MobileHotspot::start(bool leave)
{
    connect(send(this, QStringLiteral("Start"), {leave}), &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError()) {
            // The state may have moved on since the switch was drawn, and
            // the switch has to go back.
            ask();
            Q_EMIT changed();
            Q_EMIT failed(reasonText());
        }
    });
}

void MobileHotspot::stop()
{
    connect(send(this, QStringLiteral("Stop")), &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError()) {
            Q_EMIT changed();
            Q_EMIT failed(QString());
        }
    });
}

void MobileHotspot::configure(const QVariantMap &changes)
{
    connect(send(this, QStringLiteral("Configure"), {changes}), &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError()) {
            Q_EMIT changed();
            Q_EMIT failed(QString());
            return;
        }
        if (m_wantsPassword) {
            readPassword();
        }
        Q_EMIT saved();
    });
}

void MobileHotspot::readPassword()
{
    m_wantsPassword = true;
    connect(send(this, QStringLiteral("Password")), &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        const QDBusPendingReply<QString> reply = *w;
        if (!reply.isError() && reply.value() != m_password) {
            m_password = reply.value();
            Q_EMIT passwordChanged();
        }
    });
}

QString MobileHotspot::nameProblem(const QString &name) const
{
    const qsizetype bytes = name.trimmed().toUtf8().size();
    return bytes == 0 ? tr("Give the hotspot a name.") : bytes > 32 ? tr("That name is too long.") : QString();
}

QString MobileHotspot::passwordProblem(const QString &password) const
{
    if (password.size() < 8) {
        return tr("Use at least 8 characters.");
    }
    if (password.size() > 63) {
        return tr("Use 63 characters at most.");
    }
    const bool plain = std::all_of(password.cbegin(), password.cend(), [](QChar c) { return c.unicode() >= 0x20 && c.unicode() < 0x7f; });
    return plain ? QString() : tr("Use letters without accents, digits and signs only.");
}
