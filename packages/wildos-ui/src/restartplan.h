#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>

// The update restart that is on its way, for the countdown over the lock
// screen and the screen saver (RestartCountdown.qml). wildos-dialogs, which
// makes the restart, writes when it comes to the runtime folder and says
// every half minute that it still stands; a time nobody stands behind any
// more is not shown. The folder is watched, so nothing runs while no restart
// is planned.
class RestartPlan : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Off while nobody can see it, such as with the screens off.
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    // Seconds until the PC restarts, 0 once it is restarting and -1 when no
    // restart is planned.
    Q_PROPERTY(int seconds READ seconds NOTIFY secondsChanged)

public:
    explicit RestartPlan(QObject *parent = nullptr);

    bool running() const { return m_running; }
    void setRunning(bool running);
    int seconds() const { return m_seconds; }

    // What seconds is for a restart at `at` that was last confirmed at
    // `told`, all in milliseconds since 1970.
    static int secondsLeft(qint64 at, qint64 told, qint64 now);

Q_SIGNALS:
    void runningChanged();
    void secondsChanged();

private:
    void read();
    void update();

    QString m_folder;
    QFileSystemWatcher m_watcher;
    QTimer m_tick;
    qint64 m_at = 0;
    qint64 m_told = 0;
    bool m_running = true;
    int m_seconds = -1;
};
