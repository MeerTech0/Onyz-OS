#pragma once

#include <QObject>
#include <QString>

#include <functional>

// Waits until a phone shows its storage. A phone plugged in is there before
// it can be opened: it has nothing to show until access is allowed on its own
// screen, and allowing it takes the phone away for a moment and brings it
// back. KDE's phone service (kmtpd) says what it has.
class PhoneReady : public QObject
{
    Q_OBJECT

public:
    // connected: whether this is still the same connection of the phone. When
    // it no longer is, nothing more is said; the phone is back as a new one.
    // done: true once there is storage, false when there is none after tries.
    PhoneReady(const QString &udi, int tries, std::function<bool()> connected, std::function<void(bool)> done, QObject *parent);

    static inline int intervalMs = 1000;

private:
    void look();
    void device(const QStringList &paths);
    void again();

    QString m_udi;
    int m_tries;
    std::function<bool()> m_connected;
    std::function<void(bool)> m_done;
};
