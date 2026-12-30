// wildos-notes: Notes, the Onyz OS notes app. Every note is a Markdown file
// in ~/Notes, one folder per notebook, so they read the same in any editor.
// Nothing goes online.
//
//   wildos-notes            the Notes window
//   wildos-notes --quick    a quick note, the window Super+Alt+N opens
//
// One instance: a second start hands its arguments to the running one.

#include "notesapp.h"
#include "notestore.h"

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
    // platform theme hand the picture dialog to the Onyz OS file dialog.
    QApplication app(argc, argv);
    // KDBusService takes the D-Bus name org.wildos.notes from this domain
    // and name, the name in the desktop file.
    app.setOrganizationDomain(QStringLiteral("wildos.org"));
    app.setOrganizationName(QStringLiteral("wildos"));
    app.setApplicationName(QStringLiteral("notes"));
    app.setApplicationDisplayName(QStringLiteral("Notes"));
    app.setApplicationVersion(QStringLiteral(WILDOS_NOTES_VERSION));
    app.setDesktopFileName(QStringLiteral("org.wildos.notes"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("wildos-notes")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Onyz OS Notes"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("quick"), QStringLiteral("Open a quick note.")});
    parser.process(app);

    KDBusService service(KDBusService::Unique);

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setDefaultAlphaBuffer(true);

    // Declared before the engine, which only borrows it.
    Incubation incubation;
    QQmlApplicationEngine engine;
    engine.setIncubationController(&incubation);
    NotesApp *notes = NotesApp::instance();
    notes->setEngine(&engine);
    NoteStore::instance();
    QObject::connect(&service, &KDBusService::activateRequested, notes, [notes](const QStringList &arguments, const QString &) {
        notes->handle(arguments);
    });

    if (parser.isSet(QStringLiteral("quick"))) {
        notes->quickNote();
        return app.exec();
    }

    QQmlComponent home(&engine);
    QPointer<QObject> built;
    // Once the event loop runs, which closing or quitting from here needs.
    QMetaObject::invokeMethod(&app, [&]() {
        home.loadFromModule("WildOS.Notes", "Main");
        QObject *object = home.create();
        if (!object) {
            qWarning().noquote() << home.errorString();
            QCoreApplication::exit(1);
            return;
        }
        built = object;
        QQmlEngine::setObjectOwnership(object, QQmlEngine::CppOwnership);
        object->setParent(&engine);
        auto *window = qobject_cast<QQuickWindow *>(object);
        notes->setMainWindow(window);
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
