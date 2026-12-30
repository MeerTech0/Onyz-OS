#pragma once

#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

class QProcess;

// Notices a network that wants the person to sign in on a page of its own
// first, as hotels, cafes and trains have (#645). Hotels have it on the cable
// in the room too.
//
// NetworkManager can look for these itself, but only by asking a server
// every few minutes for as long as the computer is on, and if that server is
// ever ill it calls every network limited or a sign-in page, which the
// network icon and apps then believe. So its check stays off, and this asks
// once each time a network is joined (NetShared::signInAddress). The
// address only ever sends people on to its own HTTPS, so any other answer
// came from somebody in between, and that counts only when no real server
// answers over HTTPS either. No answer at all changes nothing.
//
// Only while a sign-in page is in the way is NetworkManager's check on,
// through a file in /run that goes with the page or at the next start-up.
// It then reports the sign-in page itself, which is what Plasma's
// notification, the network icon and Settings go by.
class SignInPage : public QObject
{
    Q_OBJECT

public:
    enum Answer {
        Nothing,
        Internet,
        SomebodyElse,
    };

    explicit SignInPage(QObject *parent = nullptr);

    // The person opens the sign-in page. Its names, and whatever else the
    // page needs, only the network's own servers know, so it goes on those,
    // unencrypted, until the internet answers, the network is left or
    // signInLongest is over. The address to open, or nothing when no
    // sign-in page is in the way.
    QString open();

    // What the answer to a request for http://host/ says.
    static Answer read(int status, const QString &location, const QString &managerStatus, const QString &host);

Q_SIGNALS:
    // Signing in ended, or the network's DNS was put back.
    void dnsChanged();

private Q_SLOTS:
    void managerChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);
    void look();

private:
    void ask();
    void confirm();
    void settle(Answer answer);
    void stop();
    void show();
    void clear();
    void reloadManager();
    void plainDns();
    void encryptedDns();
    QProcess *curl(const QStringList &args);

    // The connection being looked at, as NetworkManager's path to it.
    QString m_network;
    bool m_shown = false;
    // The network interface on its network's own servers, while signing in.
    QString m_plain;
    QTimer m_plainLongest;
    int m_silent = 0;
    QElapsedTimer m_since;
    QTimer m_soon;
    QTimer m_again;
    QFileSystemWatcher m_files;
    QProcess *m_asking = nullptr;
};
