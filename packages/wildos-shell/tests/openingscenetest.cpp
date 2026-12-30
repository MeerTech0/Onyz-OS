/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "openingscene.h"

#include <QLineF>
#include <QTest>

using namespace WildOS;

namespace
{
QImage plain(int side, const QColor &colour)
{
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    image.fill(colour);
    return image;
}

const OpeningScene::Layer *layer(const QList<OpeningScene::Layer> &all, int slot)
{
    for (const auto &l : all) {
        if (l.slot == slot) {
            return &l;
        }
    }
    return nullptr;
}

constexpr int ringSlot = 2;
constexpr int lineSlot = 4;

OpeningScene::Content waiting()
{
    return {QStringLiteral("Obsidian is taking longer than usual"), QString(), {{QStringLiteral("park"), QStringLiteral("Wait on the taskbar")}, {QStringLiteral("cancel"), QStringLiteral("Cancel")}}, true, true};
}
}

class OpeningSceneTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void liftsFromTheClick()
    {
        OpeningScene s(false, 1);
        s.setIcon(plain(256, Qt::red));
        s.lift(QPointF(-300, 480), 1000);
        s.advance(1000);
        QCOMPARE(s.iconRect().center(), QPointF(-300, 480));
        QVERIFY(std::abs(s.iconRect().width() - 128 * 0.234) < 0.01);
        s.advance(1300);
        QVERIFY(s.flying());
        QVERIFY(s.iconRect().center().y() < 480 && s.iconRect().center().y() > 0);
        // The settle goes slightly past its size, never far.
        double most = 0;
        int rested = 1000;
        for (; s.phase() != OpeningScene::Phase::Resting && rested < 3000; rested += 8) {
            s.advance(rested);
            most = std::max(most, s.iconRect().width());
        }
        rested -= 8;
        QVERIFY(most > 128 && most < 140);
        QVERIFY(rested < 2200);
        QVERIFY(std::abs(s.iconRect().center().y()) < 0.4);
        // It floats up by 7 and back.
        s.advance(rested + 3200);
        QVERIFY(std::abs(s.iconRect().center().y() + 7) < 0.1);
        s.advance(rested + 6400);
        QVERIFY(std::abs(s.iconRect().center().y()) < 0.1);
    }

    void quickAppsHaveNoWords()
    {
        OpeningScene s(false, 1);
        s.setIcon(plain(256, Qt::red));
        s.setContent({QStringLiteral("Opening Obsidian"), QString(), {}, false, true}, 0);
        s.lift(QPointF(0, 400), 0);
        s.advance(5000);
        QVERIFY(!layer(s.layers(), lineSlot));
        s.open(5000);
        // The first frame can be late: a new window takes a moment to draw.
        s.advance(5120);
        QCOMPARE(layer(s.layers(), OpeningScene::iconSlot)->opacity, 1.0);
        s.advance(5130);
        QVERIFY(layer(s.layers(), OpeningScene::iconSlot));
        s.advance(5120 + 400);
        QVERIFY(!layer(s.layers(), OpeningScene::iconSlot));
        s.advance(5120 + 601);
        QCOMPARE(s.phase(), OpeningScene::Phase::Gone);
        QCOMPARE(s.softness(), 0.0);
    }

    void wordsWaitForTheIcon()
    {
        OpeningScene s(false, 1);
        s.setContent(waiting(), 0);
        s.lift(QPointF(0, 400), 0);
        s.advance(500);
        QVERIFY(!layer(s.layers(), lineSlot));
        QVERIFY(s.buttonAt(QPointF(0, 200)).isEmpty());
        s.advance(730);
        s.advance(745);
        QVERIFY(!layer(s.layers(), lineSlot));
        s.advance(751);
        s.advance(1200);
        QCOMPARE(layer(s.layers(), lineSlot)->opacity, 1.0);
    }

    void onlyTheButtonsTakeClicks()
    {
        OpeningScene s(false, 1);
        s.setContent(waiting(), 0);
        s.lift(std::nullopt, 0);
        s.advance(800);
        s.advance(1300);
        QSet<QString> found;
        int inside = 0;
        for (int x = -720; x <= 720; x += 4) {
            for (int y = -390; y <= 510; y += 4) {
                const QString b = s.buttonAt(QPointF(x, y));
                if (!b.isEmpty()) {
                    found.insert(b);
                    ++inside;
                }
            }
        }
        QCOMPARE(found, (QSet<QString>{QStringLiteral("park"), QStringLiteral("cancel")}));
        QVERIFY(inside * 16 < 400 * 40);
        s.leave(QPointF(0, 480), 1300, false);
        s.advance(1310);
        QVERIFY(s.buttonAt(QPointF(-40, 210)).isEmpty());
    }

    void eachLineReplacesTheLast()
    {
        OpeningScene s(false, 1);
        s.setContent({QStringLiteral("Starting Windows"), QString(), {}, true, true}, 0);
        s.lift(std::nullopt, 0);
        s.advance(800);
        s.advance(1300);
        s.setContent({QStringLiteral("Signing in"), QString(), {}, true, true}, 1300);
        s.advance(1400);
        const auto during = s.layers();
        QVERIFY(layer(during, 3) && layer(during, lineSlot));
        QVERIFY(layer(during, 3)->rect.center().y() < layer(during, lineSlot)->rect.center().y());
        s.advance(1651);
        QVERIFY(!layer(s.layers(), 3));
        QCOMPARE(layer(s.layers(), lineSlot)->opacity, 1.0);
    }

    void goesToTheTaskbarFromWhereItIs()
    {
        OpeningScene s(false, 1);
        s.setIcon(plain(256, Qt::red));
        s.lift(QPointF(0, 400), 0);
        s.advance(200);
        const QRectF was = s.iconRect();
        s.leave(QPointF(-100, 480), 200, false);
        s.advance(200);
        QCOMPARE(s.iconRect(), was);
        s.advance(619);
        QVERIFY(QLineF(s.iconRect().center(), QPointF(-100, 480)).length() < 4);
        s.advance(801);
        QCOMPARE(s.phase(), OpeningScene::Phase::Gone);
        // And comes back.
        s.lift(QPointF(-100, 480), 900, true);
        s.advance(2300);
        QCOMPARE(s.phase(), OpeningScene::Phase::Resting);
    }

    void theRingComesWithoutWords()
    {
        // Asked for at 0, lifted at 400 once it proved slow.
        OpeningScene s(false, 1);
        s.setIcon(plain(256, Qt::red));
        s.lift(QPointF(0, 400), 400, false, 0);
        s.advance(1090);
        QVERIFY(!layer(s.layers(), ringSlot));
        s.advance(1101);
        s.advance(1450);
        QCOMPARE(layer(s.layers(), ringSlot)->opacity, 1.0);
        QVERIFY(!layer(s.layers(), lineSlot));
        s.open(1450);
        s.advance(1450);
        s.advance(1650);
        QVERIFY(!layer(s.layers(), ringSlot));
    }

    void turnsRoundWithoutAJump()
    {
        OpeningScene s(false, 1);
        s.setIcon(plain(256, Qt::red));
        s.lift(QPointF(0, 400), 0);
        QRectF was;
        double fastest = 0;
        for (int t = 0; t <= 1600; t += 4) {
            if (t == 160) {
                s.leave(QPointF(-200, 480), t, false);
            } else if (t == 280) {
                s.lift(QPointF(-200, 480), t, true);
            } else if (t == 1400) {
                s.leave(QPointF(-200, 480), t, true);
            }
            s.advance(t);
            const QRectF is = s.iconRect();
            if (t > 0) {
                fastest = std::max(fastest, QLineF(is.center(), was.center()).length());
            }
            was = is;
        }
        // 480 px in a third of a second is never more than this in 4 ms.
        QVERIFY2(fastest < 22, qPrintable(QString::number(fastest)));
    }

    void reducedMotionOnlyFades()
    {
        OpeningScene s(true, 1);
        s.setIcon(plain(256, Qt::red));
        s.setContent(waiting(), 0);
        s.lift(QPointF(0, 400), 0);
        for (int t = 0; t < 4000; t += 50) {
            s.advance(t);
            QCOMPARE(s.iconRect(), QRectF(-64, -64, 128, 128));
        }
        const double top = layer(s.layers(), lineSlot)->rect.top();
        s.open(4000);
        s.advance(4100);
        QCOMPARE(s.iconRect(), QRectF(-64, -64, 128, 128));
        QCOMPARE(layer(s.layers(), lineSlot)->rect.top(), top);
    }

    void smallIconsKeepTheirSize()
    {
        const auto width = [](int side, double scale) {
            OpeningScene s(false, 1);
            s.setScale(scale);
            s.setIcon(plain(side, Qt::red));
            s.lift(std::nullopt, 0);
            s.advance(1000);
            const auto layers = s.layers();
            const QImage image = *layer(layers, OpeningScene::iconSlot)->image;
            int first = -1;
            int last = -1;
            for (int x = 0; x < image.width(); ++x) {
                if (qRed(image.pixel(x, image.height() / 2)) > 128) {
                    first = first < 0 ? x : first;
                    last = x;
                }
            }
            return last - first + 1;
        };
        QCOMPARE(width(48, 1), 48);
        QCOMPARE(width(256, 1), 128);
        QCOMPARE(width(256, 1.5), 192);
    }

    void theGlowIsTheIconsColour()
    {
        // A small orange mark on a grey plate still gives orange.
        QImage icon = plain(128, QColor(90, 90, 90));
        for (int y = 40; y < 88; ++y) {
            for (int x = 40; x < 88; ++x) {
                icon.setPixelColor(x, y, QColor(240, 110, 20));
            }
        }
        const int hue = OpeningScene::glowOf(icon).hsvHue();
        QVERIFY(hue > 15 && hue < 35);
        QVERIFY(OpeningScene::glowOf(plain(64, QColor(40, 40, 40))).hsvSaturation() < 40);
        QVERIFY(OpeningScene::glowOf(QImage()).isValid());
    }

    void longLinesAreCut()
    {
        OpeningScene s(false, 1);
        s.setContent({QString(400, QLatin1Char('m')), QString(400, QLatin1Char('m')), {}, true, true}, 0);
        s.lift(std::nullopt, 0);
        s.advance(800);
        s.advance(1300);
        QVERIFY(layer(s.layers(), lineSlot)->rect.width() <= 700 + 34);
    }
};

QTEST_MAIN(OpeningSceneTest)
#include "openingscenetest.moc"
