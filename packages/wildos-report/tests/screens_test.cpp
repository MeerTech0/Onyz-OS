#include "screens.h"

#include <QTest>

class ScreensTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void fractionalScaleKeepsTheRealSize()
    {
        const QByteArray json = R"({"outputs":[
            {"name":"DP-3","connected":true,"enabled":true,"scale":1.75,"currentModeId":"2","modes":[
                {"id":"1","refreshRate":30,"size":{"width":1920,"height":1080}},
                {"id":"2","refreshRate":59.997,"size":{"width":3840,"height":2160}}]},
            {"name":"HDMI-A-2","connected":true,"enabled":false,"scale":1,"currentModeId":"1","modes":[
                {"id":"1","refreshRate":60,"size":{"width":1920,"height":1080}}]}]})";
        QCOMPARE(Screens::fromKscreen(json), QStringList{QStringLiteral("3840 x 2160 at 175%, 60 Hz (DP-3)")});
    }

    void nothingUsable()
    {
        QVERIFY(Screens::fromKscreen({}).isEmpty());
        QVERIFY(Screens::fromKscreen("not json").isEmpty());
    }
};

QTEST_GUILESS_MAIN(ScreensTest)
#include "screens_test.moc"
