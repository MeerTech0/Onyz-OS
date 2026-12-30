#include "phoneready.h"

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QtTest>

// What kmtpd shows on the bus, as far as PhoneReady looks.
class FakeStorage : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kmtp.Storage")
    Q_PROPERTY(QString description MEMBER description)
public:
    QString description = QStringLiteral("Internal storage");
};

class FakeDevice : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kmtp.Device")
    Q_PROPERTY(QString udi MEMBER udi)
public:
    QString udi;
};

class FakeDaemon : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kmtp.Daemon")
public:
    QList<QDBusObjectPath> devices;
public Q_SLOTS:
    QList<QDBusObjectPath> listDevices() { return devices; }
};

class PhoneReadyTest : public QObject
{
    Q_OBJECT

    const QString m_udi = QStringLiteral("/org/kde/solid/udev/sys/devices/usb2/2-1");
    FakeDaemon m_daemon;
    FakeDevice m_other;
    FakeDevice m_phone;
    FakeStorage m_storage;
    QDBusConnection m_bus = QDBusConnection::sessionBus();
    int m_ready = 0;
    int m_not = 0;
    bool m_connected = true;

    void wait(int tries)
    {
        new PhoneReady(m_udi, tries, [this] { return m_connected; }, [this](bool ready) { ++(ready ? m_ready : m_not); }, this);
    }
    QString path(int n) { return QStringLiteral("/modules/kmtpd/device%1").arg(n); }

private Q_SLOTS:
    void initTestCase()
    {
        PhoneReady::intervalMs = 50;
        m_other.udi = QStringLiteral("/org/kde/solid/udev/sys/devices/usb2/2-9");
        m_phone.udi = m_udi;
        QVERIFY(m_bus.registerObject(QStringLiteral("/modules/kmtpd"), &m_daemon, QDBusConnection::ExportAllSlots));
        QVERIFY(m_bus.registerObject(path(0), &m_other, QDBusConnection::ExportAllProperties));
        QVERIFY(m_bus.registerObject(path(1), &m_phone, QDBusConnection::ExportAllProperties));
        QVERIFY(m_bus.registerService(QStringLiteral("org.kde.kmtpd5")));
    }
    void init()
    {
        m_daemon.devices.clear();
        m_bus.unregisterObject(path(1) + QStringLiteral("/storage0"));
        m_ready = m_not = 0;
        m_connected = true;
    }
    void waitsForStorage()
    {
        wait(100);
        QTest::qWait(200);
        QCOMPARE(m_ready + m_not, 0);
        m_daemon.devices = {QDBusObjectPath(path(0)), QDBusObjectPath(path(1))};
        QTest::qWait(200);
        QCOMPARE(m_ready + m_not, 0);
        m_bus.registerObject(path(1) + QStringLiteral("/storage0"), &m_storage, QDBusConnection::ExportAllProperties);
        QTRY_COMPARE(m_ready, 1);
        QTest::qWait(200);
        QCOMPARE(m_ready, 1);
        QCOMPARE(m_not, 0);
    }
    void anotherPhoneIsNotThisOne()
    {
        m_daemon.devices = {QDBusObjectPath(path(0))};
        m_bus.registerObject(path(0) + QStringLiteral("/storage0"), &m_storage, QDBusConnection::ExportAllProperties);
        wait(4);
        QTRY_COMPARE(m_not, 1);
        QCOMPARE(m_ready, 0);
        m_bus.unregisterObject(path(0) + QStringLiteral("/storage0"));
    }
    // The phone goes and comes back as it is allowed: only the new connection
    // opens, so there is one window.
    void reconnectOpensOnce()
    {
        bool first = true;
        new PhoneReady(m_udi, 100, [&first] { return first; }, [this](bool) { ++m_ready; }, this);
        QTest::qWait(120);
        first = false;
        wait(100);
        m_daemon.devices = {QDBusObjectPath(path(1))};
        m_bus.registerObject(path(1) + QStringLiteral("/storage0"), &m_storage, QDBusConnection::ExportAllProperties);
        QTRY_COMPARE(m_ready, 1);
        QTest::qWait(300);
        QCOMPARE(m_ready, 1);
    }
    void unpluggedSaysNothing()
    {
        wait(4);
        m_connected = false;
        QTest::qWait(500);
        QCOMPARE(m_ready + m_not, 0);
    }
};

QTEST_GUILESS_MAIN(PhoneReadyTest)
#include "phoneready_test.moc"
