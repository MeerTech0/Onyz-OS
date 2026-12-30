#include "system.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

class CoverUrlTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_runtime;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_runtime.isValid());
        QVERIFY(QFile::setPermissions(m_runtime.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("XDG_RUNTIME_DIR", m_runtime.path().toUtf8());
    }

    void findsTheCoverOfAStoreBrowser()
    {
        const QString tmp = m_runtime.path() + QStringLiteral("/.flatpak/com.google.Chrome/tmp");
        QVERIFY(QDir().mkpath(tmp));
        QFile cover(tmp + QStringLiteral("/.org.chromium.Chromium.cover-test"));
        QVERIFY(cover.open(QIODevice::WriteOnly));
        cover.close();
        const System system;
        QCOMPARE(system.coverUrl(QStringLiteral("file:///tmp/.org.chromium.Chromium.cover-test")), QUrl::fromLocalFile(cover.fileName()));
    }

    void leavesEveryOtherAddressAlone_data()
    {
        QTest::addColumn<QString>("address");
        QTest::newRow("none") << QString();
        QTest::newRow("web") << QStringLiteral("https://example.com/tmp/cover.jpg");
        QTest::newRow("another folder") << QStringLiteral("file:///home/live/Music/cover.jpg");
        QTest::newRow("gone") << QStringLiteral("file:///tmp/no-such-cover");
        QTest::newRow("climbing out") << QStringLiteral("file:///tmp/../etc/hostname");
    }

    void leavesEveryOtherAddressAlone()
    {
        QFETCH(QString, address);
        QCOMPARE(System().coverUrl(address), QUrl(address));
    }
};

QTEST_GUILESS_MAIN(CoverUrlTest)
#include "coverurl_test.moc"
