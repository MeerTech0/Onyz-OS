#include "signinpage.h"

#include <QTest>

// Which answers to the sign-in page check mean somebody other than the
// server gave them (#645).
class SignInPageTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void read_data()
    {
        QTest::addColumn<int>("status");
        QTest::addColumn<QString>("location");
        QTest::addColumn<QString>("manager");
        QTest::addColumn<int>("answer");
        const int nothing = SignInPage::Nothing;
        const int internet = SignInPage::Internet;
        const int somebody = SignInPage::SomebodyElse;
        const QString none;
        QTest::newRow("sent on to its own HTTPS") << 301 << QStringLiteral("https://github.com/MeerTech0/Onyz-OS/") << none << internet;
        QTest::newRow("capitals") << 308 << QStringLiteral("https://WildOS.io/") << none << internet;
        QTest::newRow("no content") << 204 << none << none << internet;
        QTest::newRow("NetworkManager's header") << 200 << none << QStringLiteral("online") << internet;
        QTest::newRow("hotel's page") << 302 << QStringLiteral("https://login.hotel.example/?u=http://wildos.io/") << none << somebody;
        QTest::newRow("router's address") << 302 << QStringLiteral("http://10.0.0.1/login") << none << somebody;
        QTest::newRow("path only") << 302 << QStringLiteral("/login") << none << somebody;
        QTest::newRow("same name, plain HTTP") << 302 << QStringLiteral("http://wildos.io/login") << none << somebody;
        QTest::newRow("name that starts the same") << 302 << QStringLiteral("https://github.com/MeerTech0/Onyz-OS.example/") << none << somebody;
        QTest::newRow("redirect to nowhere") << 302 << none << none << somebody;
        QTest::newRow("page in its place") << 200 << none << none << somebody;
        QTest::newRow("sign-in required") << 511 << none << none << somebody;
        QTest::newRow("no answer") << 0 << none << none << nothing;
        QTest::newRow("server ill") << 522 << none << none << nothing;
        QTest::newRow("blocked") << 403 << none << none << nothing;
        QTest::newRow("missing") << 404 << none << none << nothing;
    }
    void read()
    {
        QFETCH(int, status);
        QFETCH(QString, location);
        QFETCH(QString, manager);
        QFETCH(int, answer);
        QCOMPARE(int(SignInPage::read(status, location, manager, QStringLiteral("wildos.io"))), answer);
    }
};

QTEST_GUILESS_MAIN(SignInPageTest)
#include "signinpage_test.moc"
