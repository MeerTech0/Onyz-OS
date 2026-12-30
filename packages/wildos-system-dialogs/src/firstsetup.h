#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

// The "Finishing your setup" card's side of first-setup (wildos-settings),
// which finishes what was chosen in the installer after the first sign-in
// and keeps how far it has got in ~/.local/state/wildos/first-setup:
//
//   state.json  {online, finished, items: [{id, app, state, minutes,
//               percent, restart, error, needs}]}, id one of browser,
//               steam, heroic, anticheat, windows; state waiting, working,
//               done or failed; needs "settings" on an item waiting for
//               the person to finish it in Settings
//   retry       made here for Try again; first-setup takes it
//   done        first-setup has finished everything
//   closed      made here once the finished card has been closed, so it
//               never comes back
//
// Nothing is watched on a PC whose installer recorded no choices
// (/etc/wildos/first-setup.json). With nothing to finish there is no card.
class FirstSetup : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    // False while it waits for the internet.
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(bool finished READ finished NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)
    // Anti-cheat support counts from the next start-up.
    Q_PROPERTY(bool restartDue READ restartDue NOTIFY changed)
    // 0 to 1, each item weighed by the time it takes.
    Q_PROPERTY(qreal progress READ progress NOTIFY changed)
    Q_PROPERTY(bool shown READ shown NOTIFY shownChanged)

public:
    explicit FirstSetup(QObject *parent = nullptr);

    QVariantList items() const { return m_items; }
    bool online() const { return m_online; }
    bool finished() const { return m_finished; }
    bool failed() const;
    bool restartDue() const;
    qreal progress() const;
    bool shown() const;

    void watch();

    // Whether the installer's games answers are still being carried out,
    // so the card that offers Steam's settings when a launcher is
    // installed (GameReadyCard) is not asked for what was decided there.
    static bool handlesLauncher(const QString &launcher);

    Q_INVOKABLE void retry();
    // Off the screen until something needs the person (a failure or the
    // end), or until the next sign-in.
    Q_INVOKABLE void hide();
    // The finished card, closed for good.
    Q_INVOKABLE void close();
    Q_INVOKABLE void restartNow();
    // Made-up progress for design reviews (the firstsetup preview board).
    Q_INVOKABLE void demo(const QString &kind);

Q_SIGNALS:
    void changed();
    void shownChanged();
    void restartRequested();

private:
    void read();
    void apply(const QVariantMap &state);

    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QVariantList m_items;
    bool m_online = true;
    bool m_finished = false;
    bool m_closed = false;
    bool m_hidden = false;
    bool m_demo = false;
    int m_failures = 0;
    int m_waitingForYou = 0;
};
