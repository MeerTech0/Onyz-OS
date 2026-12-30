// What the mobile hotspot makes of what Wi-Fi cards say about themselves
// ("iw phy"), and which way it goes about sharing.

#include "hotspotplan.h"

#include <QSet>
#include <QTest>

using namespace HotspotPlan;

namespace
{
const QString frequencies = QStringLiteral(R"(
	Band 1:
		Bitrates (non-HT):
			* 1.0 Mbps
		Frequencies:
			* 2412.0 MHz [1] (22.0 dBm)
			* 2437.0 MHz [6] (22.0 dBm)
			* 2484.0 MHz [14] (disabled)
	Band 2:
		Frequencies:
			* 5180.0 MHz [36] (22.0 dBm)%1
			* 5260.0 MHz [52] (22.0 dBm) (no IR, radar detection)
			* 5745.0 MHz [149] (22.0 dBm)%1
)");
const QString modes = QStringLiteral(R"(	Supported interface modes:
		 * IBSS
		 * managed
%1		 * AP/VLAN
		 * monitor
)");
const QString ap = QStringLiteral("\t\t * AP\n");
const QString open;
const QString listenOnly = QStringLiteral(" (no IR)");

// An Intel card's, over two lines: two channels at once.
const QString twoChannels = QStringLiteral(R"(	valid interface combinations:
		 * #{ managed } <= 1, #{ AP, P2P-client, P2P-GO } <= 1, #{ P2P-device } <= 1,
		   total <= 3, #channels <= 2
	HT Capability overrides:
)");
const QString oneChannel = QStringLiteral(R"(	valid interface combinations:
		 * #{ managed, AP, mesh point } <= 8,
		   total <= 8, #channels <= 1, STA/AP BI must match
	Device supports scan flush.
)");
// One or the other.
const QString eitherOr = QStringLiteral(R"(	valid interface combinations:
		 * #{ managed, AP } <= 1, #{ P2P-device } <= 1,
		   total <= 2, #channels <= 1
)");
const QString never = QStringLiteral("	interface combinations are not supported\n");

Radio radio(const QString &how, const QString &limit = open, bool canShare = true)
{
    return parseRadio(QStringLiteral("Wiphy phy0\n") + frequencies.arg(limit) + modes.arg(canShare ? ap : QString()) + how);
}

Card card(const Radio &r, int joined = 0)
{
    Card c;
    c.interface = QStringLiteral("wlan0");
    c.radio = r;
    c.inUse = joined > 0;
    c.uplink = joined > 0;
    c.frequency = joined;
    c.network = joined > 0 ? QStringLiteral("Home") : QString();
    return c;
}
const QString any = QStringLiteral("auto");
const QString b24 = QStringLiteral("bg");
const QString b5 = QStringLiteral("a");
}

class HotspotPlanTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void reads()
    {
        const Radio r = radio(twoChannels);
        QVERIFY(r.ap);
        QCOMPARE(r.channels, 2);
        QCOMPARE(r.frequencies, (QList<int>{2412, 2437, 5180, 5745}));
        QCOMPARE(bands(r), (QStringList{b24, b5}));
        QCOMPARE(bands(radio(twoChannels, listenOnly)), QStringList{b24});
        QCOMPARE(radio(oneChannel).channels, 1);
        QCOMPARE(radio(eitherOr).channels, 0);
        QCOMPARE(radio(never).channels, 0);
        QVERIFY(!radio(never, open, false).ap);
        QVERIFY(!parseRadio(QString()).ap);
    }

    void refuses()
    {
        QCOMPARE(make({}, true, true, any).reason, QStringLiteral("no-wifi"));
        QCOMPARE(make({card(radio(never, open, false))}, true, true, any).reason, QStringLiteral("no-ap"));
        QCOMPARE(make({card(radio(oneChannel))}, false, true, any).reason, QStringLiteral("wifi-off"));
        QCOMPARE(make({card(radio(oneChannel))}, true, false, any).reason, QStringLiteral("no-internet"));
        QCOMPARE(make({card(radio(never), 2437)}, true, false, any).reason, QStringLiteral("own-wifi"));
    }

    // Internet from a cable, and the card free.
    void direct()
    {
        Plan p = make({card(radio(never))}, true, true, any);
        QVERIFY(p.reason.isEmpty() && !p.beside && p.leaves.isEmpty());
        QCOMPARE(p.band, b24);
        QCOMPARE(p.channel, 0);
        p = make({card(radio(never))}, true, true, b5);
        QCOMPARE(p.band, b5);
        QCOMPARE(p.channel, 36);
        // Asked for a band the card may not start on.
        QCOMPARE(make({card(radio(never, listenOnly))}, true, true, b5).band, b24);
    }

    // The same card on a network and sharing it.
    void beside()
    {
        Plan p = make({card(radio(oneChannel), 5180)}, true, false, b24);
        QVERIFY(p.beside && p.follows && p.leaves.isEmpty());
        QCOMPARE(p.band, b5);
        QCOMPARE(p.channel, 36);
        p = make({card(radio(twoChannels), 5180)}, true, false, b24);
        QVERIFY(p.beside && !p.follows);
        QCOMPARE(p.band, b24);
        p = make({card(radio(twoChannels), 5180)}, true, false, any);
        QCOMPARE(p.channel, 36);
        // The network is on a channel nobody may start an access point on.
        QCOMPARE(make({card(radio(oneChannel), 5260)}, true, false, any).reason, QStringLiteral("own-wifi"));
        p = make({card(radio(twoChannels), 5260)}, true, false, any);
        QVERIFY(p.beside);
        QCOMPARE(p.band, b24);
        QCOMPARE(p.channel, 0);
        // 6 GHz.
        QCOMPARE(make({card(radio(oneChannel), 5975)}, true, false, any).reason, QStringLiteral("own-wifi"));
    }

    // Never without saying which network it would leave.
    void leaves()
    {
        const Plan p = make({card(radio(eitherOr), 2437)}, true, true, any);
        QVERIFY(p.reason.isEmpty() && !p.beside);
        QCOMPARE(p.leaves, QStringLiteral("Home"));
    }

    void secondCard()
    {
        Card second = card(radio(never));
        second.interface = QStringLiteral("wlan1");
        const Plan p = make({card(radio(never), 2437), second}, true, false, any);
        QCOMPARE(p.card, 1);
        QVERIFY(p.leaves.isEmpty() && !p.beside);
    }

    void details()
    {
        QCOMPARE(channelOf(2412), 1);
        QCOMPARE(channelOf(2472), 13);
        QCOMPARE(channelOf(5745), 149);
        QCOMPARE(stationCount(QStringLiteral("Station aa:bb:cc:dd:ee:ff (on wlan0)\n\trx bytes:\t1\nStation aa:bb:cc:dd:ee:00 (on wlan0)\n")), 2);
        QCOMPARE(stationCount(QString()), 0);
        QSet<QString> seen;
        for (int i = 0; i < 200; ++i) {
            const QString password = newPassword();
            QCOMPARE(password.size(), 14);
            QVERIFY(passwordFits(password));
            seen.insert(password);
        }
        QCOMPARE(seen.size(), 200);
        QVERIFY(!passwordFits(QStringLiteral("short77")));
        QVERIFY(!passwordFits(QStringLiteral("p\u00e4ssword1")));
        const QString fitted = fitName(QString(12, QChar(0x4e2d)));
        QCOMPARE(fitted.toUtf8().size(), 30);
        QVERIFY(nameFits(fitted));
        QVERIFY(!nameFits(QString()));
        QVERIFY(!nameFits(QStringLiteral("a\nb")));
    }
};

QTEST_GUILESS_MAIN(HotspotPlanTest)
#include "hotspotplan_test.moc"
