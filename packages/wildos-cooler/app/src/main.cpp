// wildos-cooler: Cooler, the Onyz OS app for liquid coolers with a screen.
// It chooses the face on the cooler's screen, sets the pump and fan speeds
// and shows the readings. Nothing goes online.
//
// One instance: a second start brings the open window forward.
//
// WILDOS_COOLER_FAKE=kraken, krakenz or none stands in for the cooler, for
// rendering the pages and for tests (see fakebackend.h).

#include "coolerapp.h"
#include "fakebackend.h"
#include "servicebackend.h"

#include <KDBusService>

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QIcon>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlIncubationController>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

namespace
{
// Builds what the windows load in the background a little at a time between
// turns of the event loop, whichever of them is open.
class Incubation : public QQmlIncubationController
{
public:
    Incubation()
    {
        m_timer.setInterval(16);
        QObject::connect(&m_timer, &QTimer::timeout, &m_timer, [this]() {
            incubateFor(12);
        });
    }

protected:
    // Runs only while something is being built, so an open app that is
    // doing nothing leaves the processor asleep.
    void incubatingObjectCountChanged(int count) override
    {
        if (count == 0) {
            m_timer.stop();
        } else if (!m_timer.isActive()) {
            m_timer.start();
        }
    }

private:
    QTimer m_timer;
};
}

int main(int argc, char *argv[])
{
    // A QApplication, not a QGuiApplication: only then does the KDE
    // platform theme hand "Save a report" to the Onyz OS file dialog.
    QApplication app(argc, argv);
    // KDBusService takes the D-Bus name org.wildos.cooler from this domain
    // and name, the name in the desktop file.
    app.setOrganizationDomain(QStringLiteral("wildos.org"));
    app.setOrganizationName(QStringLiteral("wildos"));
    app.setApplicationName(QStringLiteral("cooler"));
    app.setApplicationDisplayName(QStringLiteral("Cooler"));
    app.setApplicationVersion(QStringLiteral(WILDOS_COOLER_VERSION));
    app.setDesktopFileName(QStringLiteral("org.wildos.cooler"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("wildos-cooler")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Onyz OS Cooler"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption pageOption(QStringLiteral("page"), QStringLiteral("Open on this page: screen, cooling, lighting or about."),
                                  QStringLiteral("page"));
    parser.addOption(pageOption);
    parser.process(app);

    KDBusService service(KDBusService::Unique);

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setDefaultAlphaBuffer(true);

    const QString fake = qEnvironmentVariable("WILDOS_COOLER_FAKE");
    Cooler::Backend *backend = nullptr;
    if (fake.isEmpty()) {
        backend = new Cooler::ServiceBackend(&app);
    } else {
        backend = new Cooler::FakeBackend(fake, &app);
    }

    // Declared before the engine, which only borrows it.
    Incubation incubation;
    QQmlApplicationEngine engine;
    engine.setIncubationController(&incubation);
    auto *cooler = new CoolerApp(backend, &app);
    cooler->setEngine(&engine);
    QObject::connect(&service, &KDBusService::activateRequested, cooler, &CoolerApp::activate);

    QQmlComponent home(&engine);
    QPointer<QObject> built;
    // Once the event loop runs, which closing or quitting from here needs.
    QMetaObject::invokeMethod(&app, [&]() {
        home.loadFromModule("WildOS.Cooler", "Main");
        QObject *object = home.createWithInitialProperties({{QStringLiteral("requestedPage"), parser.value(pageOption)}});
        if (!object) {
            qWarning().noquote() << home.errorString();
            QCoreApplication::exit(1);
            return;
        }
        built = object;
        QQmlEngine::setObjectOwnership(object, QQmlEngine::CppOwnership);
        object->setParent(&engine);
        auto *window = qobject_cast<QQuickWindow *>(object);
        cooler->setMainWindow(window);
        if (window) {
            window->show();
        }
    }, Qt::QueuedConnection);
    const int code = app.exec();
    // The window goes while the engine is still whole: as the engine's child
    // it went after the QML state, and a dialog left open crashed the app on
    // its way out.
    delete built;
    return code;
}
