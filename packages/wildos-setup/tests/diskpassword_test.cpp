// Runs diskpassword.cpp for diskpassword_test.py:
//   change USER CURRENT NEXT [refuse] | resume | opens PASSWORD
#include "../src/diskpassword.h"

#include <QCoreApplication>
#include <QProcess>

#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.value(1) == QLatin1String("resume")) {
        DiskPassword::resume();
        return 0;
    }
    if (args.value(1) == QLatin1String("opens")) {
        return DiskPassword::opensDisk(args.value(2).toUtf8()) ? 0 : 1;
    }
    const QByteArray user = args.value(2).toUtf8(), next = args.value(4).toUtf8();
    const auto result = DiskPassword::change(user, args.value(3).toUtf8(), next, [&] {
        if (args.value(5) == QLatin1String("refuse")) {
            return false;
        }
        QProcess set;
        set.start(QStringLiteral("chpasswd"), {});
        set.write(user + ':' + next + '\n');
        set.closeWriteChannel();
        return set.waitForFinished() && set.exitCode() == 0;
    });
    static const char *names[] = {"changed", "old-key-left", "disk-refused", "account-refused"};
    std::puts(names[int(result)]);
    return 0;
}
