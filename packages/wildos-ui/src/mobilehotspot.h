#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QStringList>
#include <QVariantMap>

// This PC's own hotspot, for Settings and the quick settings tile, so both
// say the same in the same words. wildos-settings' wildos-network does the
// work (org.wildos.Hotspot on the system bus). A linked phone's hotspot,
// which the PC joins, is wildos-link's.
class MobileHotspot : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // Its connection in NetworkManager, for lists of networks to leave out.
    Q_PROPERTY(QString uuid READ uuid CONSTANT)
    // Something answered: false until then, and when wildos-network is gone.
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    // A Wi-Fi card here can do it.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // On, or on its way there.
    Q_PROPERTY(bool on READ on NOTIFY changed)
    // Between the two.
    Q_PROPERTY(bool changing READ changing NOTIFY changed)
    // Why it can't be turned on now ("no-wifi", "no-ap", "wifi-off",
    // "no-internet", "own-wifi"), and the same in words. Empty when it can.
    Q_PROPERTY(QString reason READ reason NOTIFY changed)
    Q_PROPERTY(QString reasonText READ reasonText NOTIFY changed)
    // The Wi-Fi network the PC would have to leave for it, or empty.
    Q_PROPERTY(QString leaves READ leaves NOTIFY changed)
    // It uses the band of the Wi-Fi network the PC is on.
    Q_PROPERTY(bool follows READ follows NOTIFY changed)
    // It went off, or never came on, without anybody asking for that;
    // statusText says why.
    Q_PROPERTY(bool ended READ ended NOTIFY changed)
    // "On, 2 devices connected".
    Q_PROPERTY(QString statusText READ statusText NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    // "auto", "bg" (2.4 GHz) or "a" (5 GHz), and what the card offers.
    Q_PROPERTY(QString band READ band NOTIFY changed)
    Q_PROPERTY(QStringList bands READ bands NOTIFY changed)
    // Minutes with nobody connected before it turns itself off, 0 for never.
    Q_PROPERTY(int idleMinutes READ idleMinutes NOTIFY changed)
    // Devices connected, or -1 when it is off or not known.
    Q_PROPERTY(int clients READ clients NOTIFY changed)
    // The connection being shared.
    Q_PROPERTY(QString source READ source NOTIFY changed)
    // Empty until readPassword().
    Q_PROPERTY(QString password READ password NOTIFY passwordChanged)
    // What a phone's camera reads to join.
    Q_PROPERTY(QString joinCode READ joinCode NOTIFY passwordChanged)

public:
    explicit MobileHotspot(QObject *parent = nullptr);

    // As in wildos-settings' src/netshared.h.
    QString uuid() const { return QStringLiteral("b1f3c0de-5a4e-4b8b-9d63-6f2a7c0e4d11"); }
    bool ready() const { return !m_status.isEmpty(); }
    bool available() const { return m_status.value(QStringLiteral("available")).toBool(); }
    bool on() const;
    bool changing() const;
    QString reason() const { return text("reason"); }
    QString reasonText() const;
    QString leaves() const { return text("leaves"); }
    bool follows() const { return m_status.value(QStringLiteral("follows")).toBool(); }
    bool ended() const { return !on() && !changing() && !text("ended").isEmpty(); }
    QString statusText() const;
    QString name() const { return text("name"); }
    QString band() const { return text("band"); }
    QStringList bands() const { return m_status.value(QStringLiteral("bands")).toStringList(); }
    int idleMinutes() const { return m_status.value(QStringLiteral("idle")).toInt(); }
    int clients() const { return m_status.value(QStringLiteral("clients"), -1).toInt(); }
    QString source() const { return text("source"); }
    QString password() const { return m_password; }
    QString joinCode() const;

    // leave: the person knows the PC will leave the Wi-Fi network it is on.
    Q_INVOKABLE void start(bool leave = false);
    Q_INVOKABLE void stop();
    // Any of name, password, band and idle.
    Q_INVOKABLE void configure(const QVariantMap &changes);
    Q_INVOKABLE void readPassword();
    // What is wrong with a name or password being typed, or empty.
    Q_INVOKABLE QString nameProblem(const QString &name) const;
    Q_INVOKABLE QString passwordProblem(const QString &password) const;

Q_SIGNALS:
    void changed();
    void passwordChanged();
    // configure() was accepted, or it or start() was not.
    void saved();
    void failed(const QString &reason);

private Q_SLOTS:
    void take(const QString &status);

private:
    QString text(const char *key) const { return m_status.value(QLatin1String(key)).toString(); }
    void ask();

    QVariantMap m_status;
    QString m_password;
    bool m_wantsPassword = false;
};
