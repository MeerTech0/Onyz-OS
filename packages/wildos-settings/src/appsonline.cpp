#include "appsonline.h"

#include <KService>
#include <KShell>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <unistd.h>

namespace
{
const QString helper = QStringLiteral("/usr/libexec/wildos/settings-apps-online");
const QString configFile = QStringLiteral("/etc/wildos/apps-online.json");
const QString runDir = QStringLiteral("/run/wildos/apps-online");
const QString statusFile = QStringLiteral("/run/wildos/apps-online/status.json");

QJsonObject readObject(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

QDateTime date(const QJsonValue &seconds)
{
    const qint64 t = seconds.toInteger();
    return t > 0 ? QDateTime::fromSecsSinceEpoch(t) : QDateTime();
}

// Which installed app a program belongs to.
class Installed
{
public:
    Installed()
    {
        const KService::List services = KService::allServices();
        for (const KService::Ptr &service : services) {
            if (!service->isApplication()) {
                continue;
            }
            const QString program = programOf(service->exec());
            if (program.isEmpty()) {
                continue;
            }
            const QString real = QFileInfo(program).canonicalFilePath();
            for (const QString &path : {program, real}) {
                // An app's own entry before its extra ones ("New window").
                if (!path.isEmpty() && (!m_byPath.contains(path) || (m_byPath.value(path)->noDisplay() && !service->noDisplay()))) {
                    m_byPath.insert(path, service);
                }
            }
            // Browsers start through a script beside the program itself.
            const QString dir = QFileInfo(real).path();
            static const QSet<QString> shared{QStringLiteral("/usr/bin"), QStringLiteral("/usr/sbin"), QStringLiteral("/usr/games"), QStringLiteral("/usr/local/bin"),
                                              QDir::homePath() + QStringLiteral("/.local/bin"), QDir::homePath() + QStringLiteral("/bin"), QDir::homePath()};
            if (!real.isEmpty() && !shared.contains(dir) && !service->noDisplay() && !m_byDir.contains(dir)) {
                m_byDir.insert(dir, service);
            }
        }
    }

    KService::Ptr find(const QString &kind, const QString &ident) const
    {
        if (kind == QLatin1String("flatpak")) {
            return KService::serviceByDesktopName(ident);
        }
        if (kind == QLatin1String("wine")) {
            return {};
        }
        if (ident.contains(QLatin1String("/ubuntu12_32/")) || ident.contains(QLatin1String("/ubuntu12_64/"))) {
            if (KService::Ptr steam = KService::serviceByDesktopName(QStringLiteral("steam"))) {
                return steam;
            }
        }
        if (KService::Ptr service = m_byPath.value(ident)) {
            return service;
        }
        return kind == QLatin1String("program") ? m_byDir.value(QFileInfo(ident).path()) : KService::Ptr();
    }

private:
    static QString programOf(const QString &exec)
    {
        const QStringList words = KShell::splitArgs(exec);
        static const QRegularExpression setting(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*="));
        for (const QString &word : words) {
            if (word == QLatin1String("env") || word == QLatin1String("/usr/bin/env") || word.contains(setting)) {
                continue;
            }
            // Every Flatpak would be "flatpak".
            if (QFileInfo(word).fileName() == QLatin1String("flatpak")) {
                return {};
            }
            return word.startsWith(QLatin1Char('/')) ? word : QStandardPaths::findExecutable(word);
        }
        return {};
    }

    QHash<QString, KService::Ptr> m_byPath;
    QHash<QString, KService::Ptr> m_byDir;
};

// A name for a program no app claims.
QString plainName(const QString &kind, const QString &ident)
{
    static const QRegularExpression game(QStringLiteral("/steamapps/common/([^/]+)/"));
    if (const auto match = game.match(ident); match.hasMatch()) {
        return match.captured(1);
    }
    QString name = ident.section(QLatin1Char('/'), -1);
    static const QRegularExpression ending(QStringLiteral("\\.(exe|appimage|py|sh|pl|js)$"), QRegularExpression::CaseInsensitiveOption);
    name.remove(ending);
    if (kind == QLatin1String("flatpak")) {
        name = name.section(QLatin1Char('.'), -1);
    }
    return name.isEmpty() ? ident : name;
}
}

AppsOnline::AppsOnline(QObject *parent)
    : QObject(parent)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(200);
    connect(&m_settle, &QTimer::timeout, this, &AppsOnline::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    refresh();
}

bool AppsOnline::available() const
{
    return QFileInfo::exists(helper);
}

void AppsOnline::watch()
{
    for (const QString &dir : {QStringLiteral("/etc/wildos"), QStringLiteral("/run/wildos"), runDir}) {
        if (QFileInfo::exists(dir) && !m_watcher.directories().contains(dir)) {
            m_watcher.addPath(dir);
        }
    }
}

void AppsOnline::refresh()
{
    watch();
    const QJsonObject cfg = readObject(configFile);
    m_on = cfg.value(QStringLiteral("on")).toBool();
    m_watching = m_on && readObject(statusFile).value(QStringLiteral("watching")).toBool();
    m_addresses.clear();
    for (const QJsonValue &v : cfg.value(QStringLiteral("addresses")).toArray()) {
        m_addresses.append(v.toString());
    }
    m_apps.clear();
    if (!m_on) {
        Q_EMIT changed();
        return;
    }

    struct App {
        QString name;
        QString icon;
        QStringList keys;
        QDateTime last;
        QDateTime tried;
        bool blocked = true;
        bool needed = false;
        QHash<QString, QPair<QDateTime, QDateTime>> to;
    };
    QHash<QString, App> found;
    const Installed installed;
    const QJsonObject blocked = cfg.value(QStringLiteral("apps")).toObject();
    const QJsonObject seen = readObject(runDir + QStringLiteral("/user-%1.json").arg(getuid())).value(QStringLiteral("apps")).toObject();
    QStringList keys = seen.keys();
    // One blocked by somebody else, or before the list was cleared.
    for (const QString &key : blocked.keys()) {
        if (!seen.contains(key)) {
            keys.append(key);
        }
    }
    for (const QString &key : std::as_const(keys)) {
        const QString kind = key.section(QLatin1Char(':'), 0, 0);
        const QString ident = key.section(QLatin1Char(':'), 1);
        const KService::Ptr service = installed.find(kind, ident);
        // Two programs of one app are one row. One that Onyz OS needs stays
        // on its own, so the rest of its app can still be blocked.
        const QJsonObject o = seen.value(key).toObject();
        const bool needed = o.value(QStringLiteral("needed")).toBool();
        const QString id = service ? service->desktopEntryName() + (needed ? QStringLiteral("!") : QString()) : key;
        App &app = found[id];
        app.name = service && !service->name().isEmpty() ? service->name() : plainName(kind, ident);
        app.icon = service && !service->icon().isEmpty() ? service->icon() : QStringLiteral("application-x-executable");
        app.keys.append(key);
        app.needed = needed;
        app.blocked = app.blocked && blocked.contains(key);
        app.last = qMax(app.last, date(o.value(QStringLiteral("last"))));
        app.tried = qMax(app.tried, date(o.value(QStringLiteral("blocked"))));
        const QJsonObject to = o.value(QStringLiteral("to")).toObject();
        for (auto it = to.begin(); it != to.end(); ++it) {
            const QJsonObject s = it.value().toObject();
            QPair<QDateTime, QDateTime> &times = app.to[it.key()];
            times.first = qMax(times.first, date(s.value(QStringLiteral("last"))));
            times.second = qMax(times.second, date(s.value(QStringLiteral("blocked"))));
        }
    }

    const auto latest = [](const QVariant &v) {
        const QVariantMap m = v.toMap();
        return qMax(m.value(QStringLiteral("last")).toDateTime(), m.value(QStringLiteral("tried")).toDateTime());
    };
    const auto newestFirst = [&latest](const QVariant &a, const QVariant &b) {
        return latest(a) > latest(b);
    };
    for (auto it = found.begin(); it != found.end(); ++it) {
        QVariantList to;
        for (auto a = it->to.begin(); a != it->to.end(); ++a) {
            const QString address = a.key();
            const bool stopped = std::any_of(m_addresses.cbegin(), m_addresses.cend(), [&address](const QString &b) {
                return address == b || address.endsWith(QLatin1Char('.') + b);
            });
            to.append(QVariantMap{{QStringLiteral("address"), address},
                                  {QStringLiteral("last"), a->first},
                                  {QStringLiteral("tried"), a->second},
                                  {QStringLiteral("blocked"), stopped},
                                  {QStringLiteral("number"), !QHostAddress(address).isNull()}});
        }
        std::stable_sort(to.begin(), to.end(), newestFirst);
        m_apps.append(QVariantMap{{QStringLiteral("id"), it.key()},
                                  {QStringLiteral("name"), it->name},
                                  {QStringLiteral("icon"), it->icon},
                                  {QStringLiteral("keys"), it->keys},
                                  {QStringLiteral("last"), it->last},
                                  {QStringLiteral("tried"), it->tried},
                                  {QStringLiteral("blocked"), it->blocked},
                                  {QStringLiteral("needed"), it->needed},
                                  {QStringLiteral("addresses"), to}});
    }
    std::stable_sort(m_apps.begin(), m_apps.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("name")).toString().localeAwareCompare(b.toMap().value(QStringLiteral("name")).toString()) < 0;
    });
    std::stable_sort(m_apps.begin(), m_apps.end(), newestFirst);
    Q_EMIT changed();
}

QString AppsOnline::toAddress(const QString &text) const
{
    QString t = text.trimmed();
    if (t.contains(QLatin1String("://"))) {
        t = QUrl(t).host();
    } else if (QHostAddress(t).isNull()) {
        t = t.section(QLatin1Char('/'), 0, 0).section(QLatin1Char(':'), 0, 0);
    }
    const QHostAddress ip(t);
    if (!ip.isNull() && (t.contains(QLatin1Char(':')) || t.count(QLatin1Char('.')) == 3)) {
        return ip.isLoopback() || ip.isMulticast() || ip == QHostAddress(QHostAddress::AnyIPv4) || ip == QHostAddress(QHostAddress::AnyIPv6) ? QString()
                                                                                                                                         : ip.toString();
    }
    t = QString::fromLatin1(QUrl::toAce(t)).toLower();
    if (t.startsWith(QLatin1String("www."))) {
        t = t.mid(4);
    }
    static const QRegularExpression name(QStringLiteral("^([a-z0-9_]([a-z0-9_-]{0,61}[a-z0-9_])?\\.)+[a-z][a-z0-9-]{1,62}$"));
    return name.match(t).hasMatch() ? t : QString();
}

void AppsOnline::readOutput()
{
    while (m_process && m_process->canReadLine()) {
        const QString line = QString::fromUtf8(m_process->readLine()).trimmed();
        if (line.startsWith(QLatin1String("progress "))) {
            m_progress = line.mid(9).toInt();
            Q_EMIT busyChanged();
        } else if (line.startsWith(QLatin1String("step "))) {
            m_step = line.mid(5);
            Q_EMIT busyChanged();
        } else if (!line.isEmpty()) {
            m_lastLine = line;
        }
    }
}

void AppsOnline::run(const QStringList &args, const QString &what)
{
    if (m_process) {
        return;
    }
    m_busyWhat = what;
    m_progress = -1;
    m_step.clear();
    m_lastLine.clear();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyRead, this, &AppsOnline::readOutput);
    connect(m_process, &QProcess::finished, this, [this, what](int code, QProcess::ExitStatus status) {
        readOutput();
        const QString last = m_lastLine;
        m_process->deleteLater();
        m_process = nullptr;
        m_busyWhat.clear();
        refresh();
        Q_EMIT busyChanged();
        if (status == QProcess::NormalExit && code == 0) {
            Q_EMIT done(what);
        } else if (status != QProcess::NormalExit || (code != 126 && code != 127)) {
            // 126 and 127: the password prompt was dismissed.
            Q_EMIT failed(last.isEmpty() ? tr("Something went wrong. Nothing was changed.") : last);
        }
    });
    Q_EMIT busyChanged();
    m_process->start(QStringLiteral("pkexec"), QStringList{helper} + args);
}

void AppsOnline::setOn(bool on)
{
    const QString word = on ? QStringLiteral("on") : QStringLiteral("off");
    run({word}, word);
}

void AppsOnline::setBlocked(const QString &id, bool blocked)
{
    for (const QVariant &v : std::as_const(m_apps)) {
        const QVariantMap app = v.toMap();
        if (app.value(QStringLiteral("id")).toString() != id) {
            continue;
        }
        QStringList args{blocked ? QStringLiteral("block") : QStringLiteral("allow")};
        const QStringList keys = app.value(QStringLiteral("keys")).toStringList();
        for (const QString &key : keys) {
            args << key.section(QLatin1Char(':'), 0, 0) << key.section(QLatin1Char(':'), 1);
        }
        run(args, id);
        return;
    }
}

void AppsOnline::setAddressBlocked(const QString &address, bool blocked)
{
    run({blocked ? QStringLiteral("block-address") : QStringLiteral("allow-address"), address}, QStringLiteral("address:") + address);
}

void AppsOnline::clear()
{
    run({QStringLiteral("clear")}, QStringLiteral("clear"));
}
