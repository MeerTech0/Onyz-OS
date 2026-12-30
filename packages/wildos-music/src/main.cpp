// wildos-music: Music, the Onyz OS music player. Plays the songs in the
// Music folder; playlists are .m3u8 files beside them. Nothing goes online.
//
//   wildos-music              the Music window
//   wildos-music FILE...      plays songs or playlists, as Files opens them
//
// One instance: a second start hands its arguments to the running one.

#include "library.h"
#include "mpris.h"
#include "musicapp.h"
#include "player.h"
#include "playlists.h"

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
    // Songs need no video hardware. Unless told so, Qt's player tries every
    // kind of video decoder and encoder the graphics card has before the
    // window can open: most of a second and 200 MB with an NVIDIA card. A
    // lone comma is an empty list.
    qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", ",");
    qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", ",");
    // A QApplication, not a QGuiApplication: only then does the KDE
    // platform theme hand dialogs to the Onyz OS ones.
    QApplication app(argc, argv);
    // KDBusService takes the D-Bus name org.wildos.music from this domain
    // and name, the name in the desktop file.
    app.setOrganizationDomain(QStringLiteral("wildos.org"));
    app.setOrganizationName(QStringLiteral("wildos"));
    app.setApplicationName(QStringLiteral("music"));
    app.setApplicationDisplayName(QStringLiteral("Music"));
    app.setApplicationVersion(QStringLiteral(WILDOS_MUSIC_VERSION));
    app.setDesktopFileName(QStringLiteral("org.wildos.music"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("wildos-music")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Onyz OS Music"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("files"), QStringLiteral("Songs or playlists to play."), QStringLiteral("[files...]"));
    parser.process(app);

    KDBusService service(KDBusService::Unique);

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setDefaultAlphaBuffer(true);

    Library::instance();
    Playlists::instance();
    Player::instance();
    MusicApp *music = MusicApp::instance();
    Mpris mpris(&app);
    QObject::connect(&mpris, &Mpris::raiseRequested, music, &MusicApp::showMain);

    // Declared before the engine, which only borrows it.
    Incubation incubation;
    QQmlApplicationEngine engine;
    engine.setIncubationController(&incubation);
    // The mini player's close button calls Qt.quit(), which
    // QQmlApplicationEngine only wires up when it loads a window itself.
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QCoreApplication::quit, Qt::QueuedConnection);
    music->setEngine(&engine);
    QObject::connect(&service, &KDBusService::activateRequested, music, [music](const QStringList &arguments, const QString &workingDirectory) {
        music->handle(arguments, workingDirectory);
    });

    QQmlComponent home(&engine);
    QPointer<QObject> built;
    // Once the event loop runs, which closing or quitting from here needs.
    QMetaObject::invokeMethod(&app, [&]() {
        home.loadFromModule("WildOS.Music", "Main");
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
        music->setMainWindow(window);
        if (window) {
            window->show();
        }
        QStringList files;
        for (const QString &arg : parser.positionalArguments()) {
            files.append(arg.contains(QLatin1String("://")) ? arg : QDir::current().absoluteFilePath(arg));
        }
        if (!files.isEmpty()) {
            Player::instance()->openFiles(files);
        }
    }, Qt::QueuedConnection);
    const int code = app.exec();
    // The window goes while the engine is still whole: as the engine's child
    // it went after the QML state, and a dialog left open crashed the app on
    // its way out.
    delete built;
    return code;
}
