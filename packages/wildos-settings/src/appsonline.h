#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

class QProcess;

// Settings > Privacy and security > Apps online. Reads the choices the root
// helper settings-apps-online keeps and the list its service writes for this
// account; every change goes through the helper, behind the admin password.
class AppsOnline : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool on READ on NOTIFY changed)
    // OpenSnitch is up. False while on means nothing is listed or blocked.
    Q_PROPERTY(bool watching READ watching NOTIFY changed)
    // Latest first: {id, name, icon, last (date, invalid when never let
    // online), tried (date it was last stopped), blocked, needed, keys (what
    // the helper calls its programs), addresses: [{address, last, tried,
    // blocked, number}]}.
    Q_PROPERTY(QVariantList apps READ apps NOTIFY changed)
    // Blocked for every app.
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    // "on", "off", "clear", "address:" and the address, or an app's id.
    Q_PROPERTY(QString busyWhat READ busyWhat NOTIFY busyChanged)
    // While OpenSnitch installs: 0 to 100, or -1 before apt says.
    Q_PROPERTY(int progress READ progress NOTIFY busyChanged)
    Q_PROPERTY(QString step READ step NOTIFY busyChanged)

public:
    explicit AppsOnline(QObject *parent = nullptr);

    bool available() const;
    bool on() const { return m_on; }
    bool watching() const { return m_watching; }
    QVariantList apps() const { return m_apps; }
    QStringList addresses() const { return m_addresses; }
    bool busy() const { return m_process != nullptr; }
    QString busyWhat() const { return m_busyWhat; }
    int progress() const { return m_progress; }
    QString step() const { return m_step; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setOn(bool on);
    Q_INVOKABLE void setBlocked(const QString &id, bool blocked);
    Q_INVOKABLE void setAddressBlocked(const QString &address, bool blocked);
    Q_INVOKABLE void clear();
    // What the helper would make of what was typed or pasted: a web address
    // becomes its site. Empty when it is neither a name nor an IP address.
    Q_INVOKABLE QString toAddress(const QString &text) const;

Q_SIGNALS:
    void changed();
    void busyChanged();
    void failed(const QString &message);
    void done(const QString &what);

private:
    void run(const QStringList &args, const QString &what);
    void readOutput();
    void watch();

    QFileSystemWatcher m_watcher;
    QTimer m_settle;
    QProcess *m_process = nullptr;
    QString m_busyWhat;
    int m_progress = -1;
    QString m_step;
    QString m_lastLine;
    bool m_on = false;
    bool m_watching = false;
    QVariantList m_apps;
    QStringList m_addresses;
};
