#pragma once

#include "hotspotplan.h"

#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// The mobile hotspot: this PC's internet shared over Wi-Fi, for Settings and
// the quick settings tile (both through WildOS.UI's MobileHotspot).
//
// The sharing itself is NetworkManager's: an access point whose addresses
// are "shared", for which it runs dnsmasq and passes the traffic on. What is
// done here is what an app can't: seeing what the card can do, giving a card
// that is on a Wi-Fi network a second interface so it can stay on it,
// counting who is connected and switching off when nobody has been for a
// while. The profile only exists in NetworkManager's memory while the
// hotspot is on, so it is never among the saved networks and never comes on
// at start-up. The name, password and choices are in a file only root reads.
//
// Anyone may ask how it is doing. Changing it, and its password, are for
// whoever NetworkManager lets share this PC's connection: the person at the
// screen, with no password asked.
class Hotspot : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.Hotspot")

public:
    explicit Hotspot(QObject *parent = nullptr);

public Q_SLOTS:
    // JSON: state ("off", "starting", "on", "stopping"), available (a card
    // here can do it), reason (HotspotPlan::Plan's, why it can't be turned
    // on now), beside, leaves, follows, name, band ("auto", "bg", "a"),
    // bands (what the card offers), usedBand, idle (minutes, 0 never),
    // clients (-1 unknown), source (the network shared), ended ("idle",
    // "failed" or "stopped", why it is off when nobody turned it off).
    Q_SCRIPTABLE QString Status();
    Q_SCRIPTABLE QString Password();
    // Any of name, password, band and idle.
    Q_SCRIPTABLE void Configure(const QVariantMap &changes);
    // leave: also when the PC has to leave the Wi-Fi network it is on. It
    // is refused otherwise, so nobody is cut off without having been told.
    Q_SCRIPTABLE void Start(bool leave);
    Q_SCRIPTABLE void Stop();

Q_SIGNALS:
    Q_SCRIPTABLE void Changed(const QString &status);
    // Just before anyone could join, for the kill switch.
    void aboutToShare(const QString &interface);

private Q_SLOTS:
    void look();
    void activeStateChanged(uint state, uint reason);

private:
    struct Choices {
        QString name;
        QString password;
        QString band = QStringLiteral("auto");
        int idle = 5;
    };

    bool allowed();
    Choices choices();
    void save(const Choices &choices);
    void refuse(const QString &reason);

    QList<HotspotPlan::Card> readCards(bool *wifiOn, bool *otherUplink, QString *source);
    void begin(bool leave);
    void waitForInterface();
    void waitForRadio();
    void activate(const QString &devicePath);
    void watchActive(const QString &path);
    void end(const QString &why);
    void ended();
    void count();
    void adopt();
    void setState(const QString &state);
    void note();
    void rejoin();
    void restoreForwarding();

    QTimer m_soon;
    QTimer m_poll;
    QTimer m_limit;
    QTimer m_waiting;
    QTimer m_radio;
    QElapsedTimer m_empty;
    QString m_state = QStringLiteral("off");
    QString m_ended;
    QString m_told;
    // Somebody has asked how it is, so changes are worth working out.
    bool m_asked = false;
    bool m_restart = false;
    // Waiting for NetworkManager to answer the request to start it.
    bool m_asking = false;
    bool m_leave = false;

    HotspotPlan::Plan m_plan;
    HotspotPlan::Plan m_used;
    QStringList m_bands;
    bool m_available = false;
    // Wi-Fi is only switched off here, not by a switch on the PC, and the
    // internet comes another way: starting the hotspot turns it on.
    bool m_hardwareOn = true;
    bool m_turnsOn = false;
    QString m_source;
    QString m_usedSource;
    int m_clients = -1;

    QString m_computer;
    QString m_interface;
    QString m_active;
    // The network and card to go back to once it is off.
    QString m_backConnection;
    QString m_backDevice;
    // ip_forward before it came on.
    QString m_forward;
};
