#include "mailmarkup.h"

#include <QTest>

class MailMarkupTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void weights_data()
    {
        QTest::addColumn<QString>("html");
        QTest::addColumn<QString>("wanted");
        const auto row = [](const char *name, const char *html, const char *wanted) {
            QTest::newRow(name) << QString::fromUtf8(html) << QString::fromUtf8(wanted);
        };
        row("inline", "<p style=\"color:red;font-weight: 700;\">x</p>", "<p style=\"color:red;font-weight: bold;\">x</p>");
        row("important", "<p style='font-weight:600!important'>x</p>", "<p style='font-weight:bold!important'>x</p>");
        row("shorthand", "<p style=\"font:italic 700 16px/20px Arial\">x</p>", "<p style=\"font:italic bold 16px/20px Arial\">x</p>");
        row("sheet", "<style>.a{font-weight:600}\n.b{font-weight:400}</style>y", "<style>.a{font-weight:bold}\n.b{font-weight:400}</style>y");
        row("size is no weight", "<p style=\"font:16px/700px A;width:700px\">x</p>", "<p style=\"font:16px/700px A;width:700px\">x</p>");
        row("light", "<p style=\"font-weight:300\">x</p>", "<p style=\"font-weight:300\">x</p>");
        row("words", "<p>set font-weight:700 here</p>", "<p>set font-weight:700 here</p>");
        row("none", "plain 100 < 700", "plain 100 < 700");
    }
    void weights()
    {
        QFETCH(QString, html);
        QFETCH(QString, wanted);
        QCOMPARE(MailMarkup::boldWeights(html), wanted);
    }

    void trackers()
    {
        const QString url = QStringLiteral("https://a.example/logo.png");
        const auto tracker = [&](const char *attributes) {
            return MailMarkup::trackerTag(QStringLiteral("<img src=\"%1\" %2>").arg(url, QString::fromUtf8(attributes)), url);
        };
        QVERIFY(!tracker("style=\"line-height:0px\""));
        QVERIFY(!tracker("style=\"border-width:0px;min-height:1px;max-width:100%\""));
        QVERIFY(!tracker("width=\"120\" height=\"20\" style=\"width:120px\""));
        QVERIFY(!tracker("data-width=\"1\" width=\"100\""));
        QVERIFY(tracker("width=\"1\" height=\"1\""));
        QVERIFY(tracker("style=\"width:1px\""));
        QVERIFY(tracker("style=\"border:0; height: 0px\""));
        QVERIFY(tracker("style=\"display:none\""));
        QVERIFY(MailMarkup::trackerTag(QStringLiteral("<img>"), QStringLiteral("https://a.example/open?x=1")));
        QCOMPARE(MailMarkup::address(QStringLiteral("https://a/o?x=1&amp;y=2")), QStringLiteral("https://a/o?x=1&y=2"));
    }
};

QTEST_GUILESS_MAIN(MailMarkupTest)
#include "mailmarkup_test.moc"
