// wildos-camera: Camera, for a photo or a short video from the webcam.
// Photos go to Pictures and videos to Videos; nothing goes online.
//
// One instance: a second start brings the window of the running one forward.

#include "cameraapp.h"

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
    // Webcam pictures are small enough for the processor. Unless told so, Qt
    // tries every kind of video decoder and encoder the graphics card has
    // before the window can open. A lone comma is an empty list.
    qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", ",");
    qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", ",");
    // A QApplication, not a QGuiApplication: only then does the KDE
    // platform theme hand dialogs to the Onyz OS ones.
    QApplication app(argc, argv);
    // KDBusService takes the D-Bus name org.wildos.camera from this domain
    // and name, the name in the desktop file.
    app.setOrganizationDomain(QStringLiteral("wildos.org"));
    app.setOrganizationName(QStringLiteral("wildos"));
    app.setApplicationName(QStringLiteral("camera"));
    app.setApplicationDisplayName(QStringLiteral("Camera"));
    app.setApplicationVersion(QStringLiteral(WILDOS_CAMERA_VERSION));
    app.setDesktopFileName(QStringLiteral("org.wildos.camera"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("wildos-camera")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Onyz OS Camera"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.process(app);

    KDBusService service(KDBusService::Unique);

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setDefaultAlphaBuffer(true);

    CameraApp *camera = CameraApp::instance();

    // Declared before the engine, which only borrows it.
    Incubation incubation;
    QQmlApplicationEngine engine;
    engine.setIncubationController(&incubation);
    // Qt.quit(), once a window closed mid-recording has finished its work.
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QCoreApplication::quit, Qt::QueuedConnection);
    QObject::connect(&service, &KDBusService::activateRequested, camera, &CameraApp::showMain);

    QQmlComponent home(&engine);
    QPointer<QObject> built;
    // Once the event loop runs, which closing or quitting from here needs.
    QMetaObject::invokeMethod(&app, [&]() {
        home.loadFromModule("WildOS.Camera", "Main");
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
        camera->setMainWindow(window);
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
