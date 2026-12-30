#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>

// The notification that this Wi-Fi network wants the person to sign in on a
// page of its own, with a button that opens it. NetworkManager says so while
// wildos-network (wildos-settings) finds such a page in the way. Said once
// for each time the network is joined, and taken away once the internet
// works. Plasma's own is switched off (data/networkmanagement.notifyrc):
// Onyz OS pop-ups offer Open, and Plasma's has nothing for that to open.
class SignInNotice : public QObject
{
    Q_OBJECT

public:
    explicit SignInNotice(QObject *parent = nullptr);

private Q_SLOTS:
    void managerChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);
    void look();
    void activationToken(uint id, const QString &token);
    void actionInvoked(uint id, const QString &key);
    void closed(uint id, uint reason);

private:
    void show(const QString &network);
    void close();

    QString m_saidFile;
    // The page's address, which is a new one each time a network is joined.
    QString m_said;
    QString m_page;
    QString m_token;
    uint m_id = 0;
    bool m_sending = false;
};
