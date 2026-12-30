#include "firstsetup.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

namespace
{
const QString configFile = QStringLiteral("/etc/wildos/first-setup.json");

QString stateDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/wildos/first-setup");
}

// The card's estimates, which also weigh each item in the bar: Windows
// mode's half hour is most of the wait when it is chosen.
int weight(const QString &id)
{
    static const QHash<QString, int> minutes{
        {QStringLiteral("browser"), 2}, {QStringLiteral("steam"), 4}, {QStringLiteral("heroic"), 2},
        {QStringLiteral("anticheat"), 5}, {QStringLiteral("windows"), 35},
    };
    return minutes.value(id, 2);
}

QVariantMap readJson(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
}
}

FirstSetup::FirstSetup(QObject *parent)
    : QObject(parent)
{
    // first-setup writes a new file and renames it over the old one; the
    // folder changes twice for that, so it is read once things settle.
    m_settle.setSingleShot(true);
    m_settle.setInterval(150);
    connect(&m_settle, &QTimer::timeout, this, &FirstSetup::read);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
}

void FirstSetup::watch()
{
    if (!QFileInfo::exists(configFile)) {
        return;
    }
    QDir().mkpath(stateDir());
    m_watcher.addPath(stateDir());
    read();
}

bool FirstSetup::handlesLauncher(const QString &launcher)
{
    if (QFileInfo::exists(stateDir() + QStringLiteral("/done"))) {
        return false;
    }
    const QVariantMap config = readJson(configFile);
    return (launcher == QLatin1String("steam") || launcher == QLatin1String("heroic"))
        && config.value(launcher).toBool();
}

void FirstSetup::read()
{
    if (m_demo) {
        return;
    }
    m_closed = QFileInfo::exists(stateDir() + QStringLiteral("/closed"));
    apply(readJson(stateDir() + QStringLiteral("/state.json")));
}

void FirstSetup::apply(const QVariantMap &state)
{
    const bool wasShown = shown();
    m_items = state.value(QStringLiteral("items")).toList();
    m_online = state.value(QStringLiteral("online"), true).toBool();
    const bool wasFinished = m_finished;
    m_finished = state.value(QStringLiteral("finished")).toBool() && !m_items.isEmpty();
    int failures = 0;
    int waitingForYou = 0;
    for (const QVariant &v : std::as_const(m_items)) {
        const QVariantMap item = v.toMap();
        failures += item.value(QStringLiteral("state")).toString() == QLatin1String("failed");
        waitingForYou += !item.value(QStringLiteral("needs")).toString().isEmpty();
    }
    // Hidden only until there is something to say: a new failure, something
    // only the person can do, or the end.
    if (failures > m_failures || waitingForYou > m_waitingForYou || (m_finished && !wasFinished)) {
        m_hidden = false;
    }
    m_failures = failures;
    m_waitingForYou = waitingForYou;
    // Finished with nothing left to do, it closes by itself, as a finished
    // install does; a restart that is due waits for an answer.
    if (m_finished && !wasFinished && !m_demo && !restartDue()) {
        QTimer::singleShot(10 * 1000, this, &FirstSetup::close);
    }
    Q_EMIT changed();
    if (shown() != wasShown) {
        Q_EMIT shownChanged();
    }
}

bool FirstSetup::failed() const
{
    return m_failures > 0;
}

bool FirstSetup::restartDue() const
{
    for (const QVariant &v : m_items) {
        const QVariantMap item = v.toMap();
        if (item.value(QStringLiteral("state")).toString() == QLatin1String("done") && item.value(QStringLiteral("restart")).toBool()) {
            return true;
        }
    }
    return false;
}

qreal FirstSetup::progress() const
{
    qreal total = 0;
    qreal done = 0;
    for (const QVariant &v : m_items) {
        const QVariantMap item = v.toMap();
        const QString id = item.value(QStringLiteral("id")).toString();
        const QString state = item.value(QStringLiteral("state")).toString();
        const int w = weight(id);
        total += w;
        if (state == QLatin1String("done")) {
            done += w;
        } else if (state == QLatin1String("working")) {
            done += w * qBound(0, item.value(QStringLiteral("percent")).toInt(), 100) / 100.0;
        }
    }
    return total > 0 ? done / total : 0;
}

bool FirstSetup::shown() const
{
    return !m_items.isEmpty() && !m_closed && !m_hidden;
}

void FirstSetup::retry()
{
    if (m_demo) {
        return;
    }
    QFile flag(stateDir() + QStringLiteral("/retry"));
    if (flag.open(QIODevice::WriteOnly)) {
        flag.close();
    }
    // Running already, it takes the flag; finished with failures, it is
    // started again.
    QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("--user"), QStringLiteral("start"), QStringLiteral("wildos-first-setup.service")});
}

void FirstSetup::hide()
{
    const bool wasShown = shown();
    m_hidden = true;
    if (wasShown) {
        Q_EMIT shownChanged();
    }
}

void FirstSetup::close()
{
    if (!m_finished) {
        hide();
        return;
    }
    if (!m_demo) {
        QFile flag(stateDir() + QStringLiteral("/closed"));
        if (flag.open(QIODevice::WriteOnly)) {
            flag.close();
        }
    }
    const bool wasShown = shown();
    m_closed = true;
    if (wasShown) {
        Q_EMIT shownChanged();
    }
}

void FirstSetup::restartNow()
{
    close();
    Q_EMIT restartRequested();
}

void FirstSetup::demo(const QString &kind)
{
    m_demo = true;
    auto item = [](const char *id, const char *state, int minutes = 0, int percent = 0, bool restart = false) {
        return QVariantMap{{QStringLiteral("id"), QString::fromLatin1(id)}, {QStringLiteral("state"), QString::fromLatin1(state)},
                           {QStringLiteral("minutes"), minutes}, {QStringLiteral("percent"), percent},
                           {QStringLiteral("restart"), restart}, {QStringLiteral("app"), QStringLiteral("Firefox")}};
    };
    QVariantList items;
    bool finished = false;
    bool online = true;
    if (kind == QLatin1String("failed")) {
        items = {item("browser", "done"), item("steam", "failed"), item("heroic", "done"), item("anticheat", "done", 5, 0, true),
                 item("windows", "working", 31, 12)};
    } else if (kind == QLatin1String("finished")) {
        items = {item("browser", "done"), item("steam", "done"), item("anticheat", "done", 5, 0, true)};
        finished = true;
    } else if (kind == QLatin1String("offline")) {
        items = {item("browser", "waiting"), item("steam", "waiting"), item("windows", "waiting")};
        online = false;
    } else if (kind == QLatin1String("terms")) {
        QVariantMap windows = item("windows", "waiting");
        windows.insert(QStringLiteral("needs"), QStringLiteral("settings"));
        items = {item("browser", "done"), item("steam", "working", 4), windows};
    } else {
        items = {item("browser", "working", 2), item("steam", "waiting"), item("heroic", "waiting"), item("anticheat", "waiting"),
                 item("windows", "waiting")};
    }
    apply({{QStringLiteral("items"), items}, {QStringLiteral("finished"), finished}, {QStringLiteral("online"), online}});
}
