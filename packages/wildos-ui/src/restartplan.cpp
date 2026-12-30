#include "restartplan.h"

#include <KConfig>
#include <KConfigGroup>

#include <QDateTime>
#include <QDir>
#include <QStandardPaths>

namespace
{
// wildos-dialogs confirms the time every 30 seconds. Two missed in a row
// means it is gone, or the PC slept.
constexpr qint64 maximumAge = 75 * 1000;
// A clock set back by more than this makes the time worthless until it is
// written again.
constexpr qint64 clockSlack = 5 * 1000;
// The longest wait wildos-dialogs plans is 17 minutes.
constexpr qint64 maximumWait = 20 * 60 * 1000;
// Closing the apps takes at most 40 seconds before the PC restarts.
constexpr qint64 closingTime = 60 * 1000;
}

RestartPlan::RestartPlan(QObject *parent)
    : QObject(parent)
    , m_folder(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/wildos-updates"))
{
    m_tick.setSingleShot(true);
    connect(&m_tick, &QTimer::timeout, this, &RestartPlan::update);
    // The file is replaced and removed whole, which only its folder tells.
    QDir().mkpath(m_folder);
    m_watcher.addPath(m_folder);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &RestartPlan::read);
    read();
}

void RestartPlan::setRunning(bool running)
{
    if (running == m_running) {
        return;
    }
    m_running = running;
    Q_EMIT runningChanged();
    update();
}

int RestartPlan::secondsLeft(qint64 at, qint64 told, qint64 now)
{
    const qint64 age = now - told;
    const qint64 left = at - now;
    if (at <= 0 || told <= 0 || age < -clockSlack || age > maximumAge || left > maximumWait || left < -closingTime) {
        return -1;
    }
    return left <= 0 ? 0 : int((left + 999) / 1000);
}

void RestartPlan::read()
{
    const KConfig file(m_folder + QStringLiteral("/restart"), KConfig::SimpleConfig);
    const KConfigGroup restart = file.group(QStringLiteral("Restart"));
    m_at = restart.readEntry("at", qint64(0));
    m_told = restart.readEntry("time", qint64(0));
    update();
}

void RestartPlan::update()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int seconds = secondsLeft(m_at, m_told, now);
    if (m_running && seconds >= 0) {
        // On the turn of each second, so none is skipped or shown twice.
        m_tick.start(seconds > 0 ? int(m_at - now - (seconds - 1) * qint64(1000)) + 5 : 1000);
    } else {
        m_tick.stop();
    }
    if (seconds != m_seconds) {
        m_seconds = seconds;
        Q_EMIT secondsChanged();
    }
}
