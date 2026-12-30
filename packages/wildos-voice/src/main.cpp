// wildos-voice: Voice, the Onyz OS voice recorder. Records to Opus files in
// the Recordings folder, with markers, and writes transcripts on this PC
// with whisper.cpp once they are turned on. Nothing else goes online.
//
//   wildos-voice           the Voice window
//   wildos-voice FILE      opens a recording, as Files does
//
// One instance: a second start hands its arguments to the running one.

#include "mpris.h"
#include "player.h"
#include "recorder.h"
#include "recordings.h"
#include "transcripts.h"
#include "voiceapp.h"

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
    // Recordings need no video hardware. Unless told so, Qt's player tries every
    // kind of video decoder and encoder the graphics card has before the
    // window can open: most of a second and 200 MB with an NVIDIA card. A
    // lone comma is an empty list.
    qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", ",");
    qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", ",");
    // A QApplication, not a QGuiApplication: only then does the KDE
    // platform theme hand dialogs to the Onyz OS ones.
    QApplication app(argc, argv);
    // KDBusService takes the D-Bus name org.wildos.voice from this domain
    // and name, the name in the desktop file.
    app.setOrganizationDomain(QStringLiteral("wildos.org"));
    app.setOrganizationName(QStringLiteral("wildos"));
    app.setApplicationName(QStringLiteral("voice"));
    app.setApplicationDisplayName(QStringLiteral("Voice"));
    app.setApplicationVersion(QStringLiteral(WILDOS_VOICE_VERSION));
    app.setDesktopFileName(QStringLiteral("org.wildos.voice"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("wildos-voice")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Onyz OS Voice"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("A recording to open."), QStringLiteral("[file]"));
    parser.process(app);

    KDBusService service(KDBusService::Unique);

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setDefaultAlphaBuffer(true);

    Recordings *recordings = Recordings::instance();
    Player::instance();
    Recorder *recorder = Recorder::instance();
    Transcripts *transcripts = Transcripts::instance();
    VoiceApp *voice = VoiceApp::instance();
    Q_UNUSED(recordings)

    Mpris mpris(&app);
    QObject::connect(&mpris, &Mpris::raiseRequested, voice, &VoiceApp::showMain);

    QObject::connect(recorder, &Recorder::started, transcripts, &Transcripts::recordingStarted);
    QObject::connect(recorder, &Recorder::speech, transcripts, &Transcripts::speech);
    QObject::connect(recorder, &Recorder::finished, transcripts, &Transcripts::recordingFinished);
    // Quitting mid-recording keeps the recording: it is finished properly,
    // and the transcript keeps the lines made so far.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [recorder, transcripts]() {
        recorder->stopNow();
        transcripts->shutDown();
    });

    // Declared before the engine, which only borrows it.
    Incubation incubation;
    QQmlApplicationEngine engine;
    engine.setIncubationController(&incubation);
    // Qt.quit(), once a window closed mid-recording has finished its work.
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QCoreApplication::quit, Qt::QueuedConnection);
    QObject::connect(&service, &KDBusService::activateRequested, voice, [voice](const QStringList &arguments, const QString &workingDirectory) {
        voice->handle(arguments, workingDirectory);
    });
    const QStringList files = parser.positionalArguments();
    if (!files.isEmpty()) {
        voice->handle(QStringList{QCoreApplication::applicationFilePath()} + files, QDir::currentPath());
    }

    QQmlComponent home(&engine);
    QPointer<QObject> built;
    // Once the event loop runs, which closing or quitting from here needs.
    QMetaObject::invokeMethod(&app, [&]() {
        home.loadFromModule("WildOS.Voice", "Main");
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
        voice->setMainWindow(window);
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
