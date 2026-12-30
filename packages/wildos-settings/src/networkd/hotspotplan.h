#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// What a Wi-Fi card can do for the mobile hotspot and which way to use it,
// apart from everything that talks to the system, so it can be tested with
// what cards say about themselves.
namespace HotspotPlan
{

struct Radio {
    // It can be an access point at all.
    bool ap = false;
    // How many channels it can use at once with a network joined and an
    // access point up. 0 when it can't do both.
    int channels = 0;
    // The frequencies (MHz) an access point may start on here: not the ones
    // switched off, kept for listening only, or shared with radar.
    QList<int> frequencies;
};

struct Card {
    QString interface;
    QString path;
    Radio radio;
    // Switched on and able to start something.
    bool ready = true;
    // On a network, or joining one.
    bool inUse = false;
    QString network;
    QString connection;
    int frequency = 0;
    // The PC's internet comes through it.
    bool uplink = false;
};

struct Plan {
    // Why it can't be done, or empty: "no-wifi", "no-ap", "wifi-off",
    // "no-internet", "own-wifi" (the card can't share the network it is on).
    QString reason;
    int card = -1;
    // On a second interface of the card, which stays on its network.
    bool beside = false;
    // The network the card would have to leave, though the PC keeps its
    // internet some other way.
    QString leaves;
    // NetworkManager's "bg" or "a", and the channel, 0 for its own choice.
    QString band;
    int channel = 0;
    // The band is the joined network's, whatever was asked for.
    bool follows = false;
};

Radio parseRadio(const QString &iwPhyInfo);
int stationCount(const QString &iwStationDump);

// "bg" for 2.4 GHz, "a" for 5, or empty.
QString bandOf(int frequency);
int channelOf(int frequency);
QStringList bands(const Radio &radio);

// otherUplink: the PC has internet from something other than Wi-Fi.
// band: "auto", "bg" or "a".
Plan make(const QList<Card> &cards, bool wifiOn, bool otherUplink, const QString &band);

// Twelve letters and digits in threes of four, without the ones that look
// alike (0 and o, 1, i and l) and without vowels, so it never spells a word.
QString newPassword();
// Cut to the 32 bytes a network name may have, never through a letter.
QString fitName(const QString &name);
bool nameFits(const QString &name);
bool passwordFits(const QString &password);

}
