#include "colourfade.h"

#include <QTest>
#include <QVariantAnimation>

class ColourFadeTest : public QObject
{
    Q_OBJECT

    // How light a colour looks on the light theme's window.
    static float shown(const QColor &colour)
    {
        return 0.95f * (1 - colour.alphaF()) + colour.redF() * colour.alphaF();
    }

private Q_SLOTS:
    // A row's white hover giving way to the selected row's faint black.
    void neverDarkerThanEitherEnd()
    {
        const QColor hover = QColor::fromRgbF(1, 1, 1, 0.5);
        const QColor selected = QColor::fromRgbF(0, 0, 0, 0.06);
        QVariantAnimation animation;
        animation.setStartValue(hover);
        animation.setEndValue(selected);
        animation.setDuration(100);
        const float darkest = std::min(shown(hover), shown(selected));
        for (int time = 0; time <= 100; time += 5) {
            animation.setCurrentTime(time);
            QVERIFY(shown(animation.currentValue().value<QColor>()) >= darkest - 0.005f);
        }
    }

    void clearHasNoColourOfItsOwn()
    {
        const QColor half = WildOS::mixColours(QColor(Qt::transparent), QColor(255, 255, 255, 128), 0.5);
        QCOMPARE(half.red(), 255);
        QCOMPARE(half.alpha(), 64);
    }

    void solidColoursMixAsBefore()
    {
        QCOMPARE(WildOS::mixColours(QColor(0, 0, 0), QColor(200, 100, 50), 0.5).rgba(), QColor(100, 50, 25).rgba());
    }
};

QTEST_GUILESS_MAIN(ColourFadeTest)
#include "colourfade_test.moc"
