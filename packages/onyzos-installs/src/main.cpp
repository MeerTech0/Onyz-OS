// onyzos-installs: follows every install on the PC and publishes it on the
// system bus (org.onyzos.Installs) for the install card. Started by the
// bus, by PackageKit starting, or by apt's first download; leaves a minute
// after the last install ends.

#include "aptwatch.h"
#include "pkwatch.h"
#include "relay.h"
#include "service.h"
#include "types.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QFile>
#include <QLocale>
#include <QTranslator>

#include <sys/stat.h>
#include <unistd.h>

namespace
{
// The service runs outside any session, so the card's words follow the
// PC's own language, as the sign-in screen does.
void loadLanguage(QCoreApplication &app)
{
    QString lang = qEnvironmentVariable("LANG");
    QFile f(QStringLiteral("/etc/default/locale"));
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.startsWith(QLatin1String("LANG="))) {
                lang = line.mid(5).remove(QLatin1Char('"'));
            }
        }
    }
    if (lang.isEmpty()) {
        return;
    }
    const QLocale locale(lang.section(QLatin1Char('.'), 0, 0));
    QLocale::setDefault(locale);
    auto *translator = new QTranslator(&app);
    if (translator->load(locale, QStringLiteral("onyzos-installs"), QStringLiteral("_"), QStringLiteral("/usr/share/onyzos/translations"))) {
        app.installTranslator(translator);
    }
}
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("onyzos-installs"));

    if (::geteuid() != 0) {
        qCritical("onyzos-installs must run as root, started by the system bus");
        return 1;
    }
    ::umask(022);
    ::mkdir("/run/onyzos-installs", 0755);
    registerTypes();
    loadLanguage(app);

    QDBusConnection bus = QDBusConnection::systemBus();
    Service service;
    AptWatch apt(&service);
    PkWatch packagekit(&service);
    Relay relay(&service, &apt);
    Hooks hooks(&apt);
    service.setBusyCheck([&apt, &packagekit] {
        return apt.busy() || packagekit.running();
    });

    if (!service.start() || !bus.registerObject(QStringLiteral("/org/onyzos/Installs/Relay"), &relay, QDBusConnection::ExportScriptableContents)
        || !bus.registerObject(QStringLiteral("/org/onyzos/Installs/Hooks"), &hooks, QDBusConnection::ExportScriptableContents)
        || !bus.registerService(QStringLiteral("org.onyzos.Installs"))) {
        qCritical("could not take org.onyzos.Installs on the system bus: %s", qPrintable(bus.lastError().message()));
        return 1;
    }
    return app.exec();
}
