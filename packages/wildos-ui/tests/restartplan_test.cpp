#include "restartplan.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

// The time wildos-dialogs writes, as the countdown over the lock screen and
// the screen saver reads it, and above all when it must not be believed.
class RestartPlanTest : public QObject
{
    Q_OBJECT

private:
    static constexpr qint64 noon = 1798459200000;
    QTemporaryDir m_dir;

    QString path() const { return m_dir.filePath(QStringLiteral("wildos-updates/restart")); }
    void tell(qint64 left, qint64 age = 0)
    {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        QSaveFile file(path());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[Restart]\nat=" + QByteArray::number(now + left) + "\ntime=" + QByteArray::number(now - age) + '\n');
        QVERIFY(file.commit());
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_RUNTIME_DIR", m_dir.path().toLocal8Bit());
    }

    void believed_data()
    {
        QTest::addColumn<qint64>("left");
        QTest::addColumn<qint64>("age");
        QTest::addColumn<int>("seconds");
        QTest::newRow("the whole wait") << qint64(1020000) << qint64(0) << 1020;
        QTest::newRow("part of a second") << qint64(271001) << qint64(20000) << 272;
        QTest::newRow("a whole second") << qint64(271000) << qint64(20000) << 271;
        QTest::newRow("the last moment") << qint64(1) << qint64(0) << 1;
        QTest::newRow("restarting") << qint64(0) << qint64(0) << 0;
        QTest::newRow("closing apps") << qint64(-39000) << qint64(39000) << 0;
        QTest::newRow("should have restarted") << qint64(-61000) << qint64(30000) << -1;
        QTest::newRow("one confirmation missed") << qint64(200000) << qint64(61000) << 200;
        QTest::newRow("nobody confirms it") << qint64(200000) << qint64(76000) << -1;
        QTest::newRow("the PC slept") << qint64(200000) << qint64(3600000) << -1;
        QTest::newRow("the clock went back") << qint64(200000) << qint64(-60000) << -1;
        QTest::newRow("far off") << qint64(86400000) << qint64(0) << -1;
    }
    void believed()
    {
        QFETCH(qint64, left);
        QFETCH(qint64, age);
        QTEST(RestartPlan::secondsLeft(noon + left, noon - age, noon), "seconds");
    }
    void nothingWritten()
    {
        QCOMPARE(RestartPlan::secondsLeft(0, noon, noon), -1);
        QCOMPARE(RestartPlan::secondsLeft(noon, 0, noon), -1);
    }

    // From no folder at all to a time, each second of it, and gone again.
    void follows()
    {
        RestartPlan plan;
        QCOMPARE(plan.seconds(), -1);
        QSignalSpy spy(&plan, &RestartPlan::secondsChanged);
        tell(90000);
        QTRY_COMPARE(plan.seconds(), 90);
        QTRY_COMPARE(plan.seconds(), 87);
        QCOMPARE(spy.count(), 4);

        plan.setRunning(false);
        const int count = spy.count();
        QTest::qWait(1500);
        QCOMPARE(spy.count(), count);
        plan.setRunning(true);
        QVERIFY(plan.seconds() < 87);

        QVERIFY(QFile::remove(path()));
        QTRY_COMPARE(plan.seconds(), -1);
    }

    // A wildos-dialogs that died: its time goes away without a word.
    void runsOut()
    {
        RestartPlan plan;
        tell(90000, 73000);
        QTRY_COMPARE(plan.seconds(), 90);
        QTRY_COMPARE(plan.seconds(), -1);
        QVERIFY(QFile::exists(path()));
    }

    void damaged()
    {
        RestartPlan plan;
        tell(90000);
        QTRY_COMPARE(plan.seconds(), 90);
        QFile file(path());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("at=soon\n[Restart]\nat=soon\ntime=now\n");
        file.close();
        QVERIFY(QFile::rename(path(), path() + QStringLiteral("x")));
        QVERIFY(QFile::rename(path() + QStringLiteral("x"), path()));
        QTRY_COMPARE(plan.seconds(), -1);
    }
};

QTEST_GUILESS_MAIN(RestartPlanTest)
#include "restartplan_test.moc"
