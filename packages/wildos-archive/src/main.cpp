// wildos-archive: Archive, the Onyz OS archive manager. Opens ZIP, 7z,
// RAR and TAR archives and GZ, XZ, BZ2 and ZST files, and makes ZIP and 7z
// archives, on libarchive. Nothing goes online.
//
//   wildos-archive [ARCHIVE...]
//   wildos-archive --extract-here ARCHIVE...    Files' Extract here
//   wildos-archive --compress FILE...           Files' Compress...
//
// One process: a second start hands its command line to the running one.

#include "archiveapp.h"
#include "thumbnails.h"

#include <KDBusService>

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QIcon>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlIncubationController>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

#include <clocale>
#include <cstring>
#include <langinfo.h>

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
    // platform theme hand open and save dialogs to the Onyz OS file dialog.
    QApplication app(argc, argv);
    // libarchive converts names with the C library's character set; names
    // in archives are UTF-8 nearly always, and new ZIPs mark them so.
    if (!std::setlocale(LC_CTYPE, "") || std::strcmp(nl_langinfo(CODESET), "UTF-8") != 0) {
        std::setlocale(LC_CTYPE, "C.UTF-8");
    }
    // KDBusService takes the D-Bus name org.wildos.archive from this domain
    // and name, the name in the desktop file.
    app.setOrganizationDomain(QStringLiteral("wildos.org"));
    app.setOrganizationName(QStringLiteral("wildos"));
    app.setApplicationName(QStringLiteral("archive"));
    app.setApplicationDisplayName(QStringLiteral("Archive"));
    app.setApplicationVersion(QStringLiteral(WILDOS_ARCHIVE_VERSION));
    app.setDesktopFileName(QStringLiteral("org.wildos.archive"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("wildos-archive")));
    // Extract here runs with no window until it takes long enough to show
    // one, so the app ends when its jobs do, not when a window closes.
    app.setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Onyz OS Archive"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("extract-here"), QStringLiteral("Extract each archive beside it.")});
    parser.addOption({QStringLiteral("compress"), QStringLiteral("Make a new archive of these files and folders.")});
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Archives to open."), QStringLiteral("[files...]"));
    parser.process(app);

    KDBusService service(KDBusService::Unique);

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setDefaultAlphaBuffer(true);

    ArchiveApp *archiveApp = ArchiveApp::instance();

    // Declared before the engine, which only borrows it.
    Incubation incubation;
    QQmlApplicationEngine engine;
    engine.setIncubationController(&incubation);
    engine.addImageProvider(QStringLiteral("archivethumb"), new ThumbnailProvider);
    archiveApp->setEngine(&engine);
    QObject::connect(&service, &KDBusService::activateRequested, archiveApp, [archiveApp](const QStringList &arguments, const QString &workingDirectory) {
        archiveApp->handle(arguments, workingDirectory, false);
    });

    const QStringList arguments = QCoreApplication::arguments();
    if (parser.isSet(QStringLiteral("extract-here"))) {
        archiveApp->handle(arguments, QDir::currentPath(), true);
        return app.exec();
    }

    const QVariantMap first = ArchiveApp::firstWindow(arguments, QDir::currentPath());
    QQmlComponent home(&engine);
    QPointer<QObject> built;
    // Once the event loop runs, which closing or quitting from here needs.
    QMetaObject::invokeMethod(&app, [&]() {
        home.loadFromModule("WildOS.Archive", "Main");
        QObject *object = home.createWithInitialProperties(first);
        if (!object) {
            qWarning().noquote() << home.errorString();
            QCoreApplication::exit(1);
            return;
        }
        built = object;
        QQmlEngine::setObjectOwnership(object, QQmlEngine::CppOwnership);
        object->setParent(&engine);
        auto *window = qobject_cast<QQuickWindow *>(object);
        if (window) {
            window->show();
        }
        archiveApp->adopt(window);
        archiveApp->handle(arguments, QDir::currentPath(), true);
    }, Qt::QueuedConnection);
    const int code = app.exec();
    // The window goes while the engine is still whole: as the engine's child
    // it went after the QML state, and a dialog left open crashed the app on
    // its way out.
    delete built;
    return code;
}
