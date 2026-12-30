#include "launchwatcher.h"
#include "openingwatcher.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class OpeningWatcherTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsWhatKWinAnswers()
    {
        const QVariantList all = OpeningWatcher::parse(QStringLiteral(
            R"([{"id":"rdp-1-1","app":"wildos-winmode-Obsidian","title":"Obsidian","line":"Starting Windows","parked":true},)"
            R"({"id":"rdp-1-2","app":"","title":"No app","line":"","parked":false}])"));
        // One that names no app has no button to wait on.
        QCOMPARE(all.size(), 1);
        const QVariantMap one = all.first().toMap();
        QCOMPARE(one[QStringLiteral("launch")].toString(), QStringLiteral("rdp-1-1"));
        QCOMPARE(one[QStringLiteral("desktopId")].toString(), QStringLiteral("wildos-winmode-obsidian"));
        QCOMPARE(one[QStringLiteral("name")].toString(), QStringLiteral("Obsidian"));
        QCOMPARE(one[QStringLiteral("line")].toString(), QStringLiteral("Starting Windows"));
        QVERIFY(one[QStringLiteral("parked")].toBool());
    }

    void appsThatStartQuietly()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("applications")));
        const auto app = [&dir](const QString &name, const QByteArray &line) {
            QFile file(dir.filePath(QStringLiteral("applications/") + name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("[Desktop Entry]\nName=App\n" + line + "\n[Desktop Action Record]\nStartupNotify=false\n");
        };
        app(QStringLiteral("org.Test.Quiet.desktop"), "StartupNotify=false");
        app(QStringLiteral("org.test.loud.desktop"), "StartupNotify=true");
        app(QStringLiteral("org.test.unsaid.desktop"), "Icon=app");
        qputenv("XDG_DATA_HOME", dir.path().toUtf8());
        QVERIFY(LaunchWatcher::startsQuietly(QStringLiteral("applications:org.Test.Quiet.desktop")));
        QVERIFY(LaunchWatcher::startsQuietly(QStringLiteral("org.Test.Quiet")));
        QVERIFY(!LaunchWatcher::startsQuietly(QStringLiteral("org.test.loud")));
        QVERIFY(!LaunchWatcher::startsQuietly(QStringLiteral("org.test.unsaid.desktop")));
        QVERIFY(!LaunchWatcher::startsQuietly(QStringLiteral("not.there")));
        QVERIFY(!LaunchWatcher::startsQuietly(QString()));
    }

    void nothingFromAnythingElse()
    {
        QVERIFY(OpeningWatcher::parse(QString()).isEmpty());
        QVERIFY(OpeningWatcher::parse(QStringLiteral("{}")).isEmpty());
        QVERIFY(OpeningWatcher::parse(QStringLiteral("[1, null]")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(OpeningWatcherTest)
#include "openingwatchertest.moc"
