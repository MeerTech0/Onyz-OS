#pragma once

#include <QHash>
#include <QObject>
#include <QQmlEngine>

class QDBusServiceWatcher;

// Whether the app behind a notification is still there to answer a click.
// Plasma keeps a notification's buttons for as long as it is open, but its
// model doesn't say who sent it, so an app that has closed since would leave
// buttons that do nothing.
class NotificationSenders : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit NotificationSenders(QObject *parent = nullptr);

    Q_INVOKABLE bool isGone(uint id) const;

Q_SIGNALS:
    void gone(uint id);

private:
    void sent(uint id, const QString &service);
    void removed(uint id);

    friend class NotificationListener;
    QHash<uint, QString> m_senders;
    QDBusServiceWatcher *m_watcher;
};
