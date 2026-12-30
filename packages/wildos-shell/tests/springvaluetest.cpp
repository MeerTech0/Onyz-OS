#include "springvalue.h"

#include <QTest>

using namespace WildOS;

class SpringValueTest : public QObject
{
    Q_OBJECT

private:
    static SpringValue run(SpringValue spring, double seconds, int hertz)
    {
        for (int i = 0; i < seconds * hertz; ++i) {
            spring.step(1.0 / hertz);
        }
        return spring;
    }

private Q_SLOTS:
    void sameMovementOnEveryScreen_data()
    {
        QTest::addColumn<double>("response");
        QTest::addColumn<double>("damping");
        QTest::newRow("window opens") << 0.42 << 0.84;
        QTest::newRow("window minimises") << 0.36 << 1.0;
        QTest::newRow("quick settings") << 0.38 << 0.8;
        QTest::newRow("notification") << 0.44 << 0.78;
    }

    void sameMovementOnEveryScreen()
    {
        QFETCH(double, response);
        QFETCH(double, damping);
        const SpringValue start{0, 0, 1, {response, damping}};
        const SpringValue slow = run(start, 0.2, 60);
        const SpringValue fast = run(start, 0.2, 240);
        QVERIFY(std::abs(slow.value - fast.value) < 1e-9);
        QVERIFY(std::abs(slow.velocity - fast.velocity) < 1e-9);
        QVERIFY(run(start, 3, 60).settled(0.001));
    }

    void turnedRoundKeepsPlaceAndSpeed()
    {
        SpringValue spring = run({0, 0, 1, {0.42, 0.84}}, 0.1, 60);
        const double value = spring.value;
        const double velocity = spring.velocity;
        QVERIFY(velocity > 0);
        spring.to = 0;
        spring.feel = {0.36, 1};
        spring.step(0.0001);
        QVERIFY(std::abs(spring.value - value) < 0.001);
        QVERIFY(std::abs(spring.velocity - velocity) < 0.1);
        QVERIFY(run(spring, 3, 60).settled(0.001));
    }

    void minimisingNeverSwingsPast()
    {
        SpringValue spring{1, 0, 0, {0.36, 1}};
        for (int i = 0; i < 120; ++i) {
            spring.step(1.0 / 60);
            QVERIFY(spring.value >= 0);
        }
    }

    void pullingTheWrongWayGivesLess()
    {
        QCOMPARE(rubber(30, 50), 30.0);
        QVERIFY(rubber(-10, 50) > -10);
        QVERIFY(rubber(-10000, 50) > -50);
        QVERIFY(rubber(-200, 50) < rubber(-100, 50));
    }
};

QTEST_GUILESS_MAIN(SpringValueTest)
#include "springvaluetest.moc"
