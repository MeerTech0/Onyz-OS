#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>

// Lookups go to the DNS provider over TLS on a port of its own (853), and
// never in plain text. Some networks, offices and schools mostly, let that
// port nowhere, and then no website would open. The same provider answers
// the same lookups over HTTPS, which looks like any website and gets
// through. systemd-resolved can't ask that way, so there wildos-dns does:
// it listens on this computer only, and runs only while a network needs it.
class DnsRoad : public QObject
{
    Q_OBJECT

public:
    explicit DnsRoad(QObject *parent = nullptr);

public Q_SLOTS:
    void look();

private Q_SLOTS:
    void managerChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void tryDirect();
    void tryWeb();
    void takeWeb();
    void giveBack();

    QString m_network;
    QString m_device;
    QString m_provider;
    QString m_server;
    QString m_serverName;
    bool m_web = false;
    int m_tries = 0;
    int m_round = 0;
    QTimer m_soon;
    QTimer m_again;
};
