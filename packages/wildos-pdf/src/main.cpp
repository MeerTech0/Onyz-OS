// wildos-pdf: PDF, Onyz OS's app for PDF files. Pages are drawn by Poppler;
// notes, form filling and signatures are written back with Poppler too.
// Nothing goes online.
//
//   wildos-pdf [file.pdf]
//   wildos-pdf --sign file.pdf   opens with Sign chosen, for Capture's
//                                Open in PDF to sign
//
// Each file opens in a PDF of its own.

#include "document.h"
#include "pageprovider.h"
#include "signatures.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlIncubationController>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include <csignal>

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
    // Read aloud writes to Speech Dispatcher's socket; if Speech Dispatcher
    // goes away mid-reading the write should fail, not end PDF.
    std::signal(SIGPIPE, SIG_IGN);

    // A QApplication, not a QGuiApplication: only then does the KDE
    // platform theme hand open and save dialogs to the Onyz OS file dialog,
    // and the print dialog is a widget.
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("wildos-pdf"));
    app.setOrganizationDomain(QStringLiteral("wildos.io"));
    app.setApplicationDisplayName(QStringLiteral("PDF"));
    app.setApplicationVersion(QStringLiteral(WILDOS_PDF_VERSION));
    app.setDesktopFileName(QStringLiteral("org.wildos.pdf"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("wildos-pdf")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Onyz OS PDF"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("A PDF to open."));
    const QCommandLineOption sign(QStringLiteral("sign"), QStringLiteral("Open with Sign chosen."));
    parser.addOption(sign);
    parser.process(app);
    const QString arg = parser.positionalArguments().value(0);
    const QUrl url = arg.isEmpty() ? QUrl() : QUrl::fromUserInput(arg, QDir::currentPath(), QUrl::AssumeLocalFile);

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    QQuickWindow::setDefaultAlphaBuffer(true);

    // Declared before the engine, which only borrows it.
    Incubation incubation;
    QQmlApplicationEngine engine;
    engine.setIncubationController(&incubation);
    engine.addImageProvider(QStringLiteral("page"), new PageProvider);
    engine.addImageProvider(QStringLiteral("signature"), new SignatureProvider);

    // Opened before the window is built, so its first frame already has the
    // pages laid out. Main.qml says why if it failed.
    QString openError;
    if (url.isValid() && !url.isEmpty()) {
        openError = PdfDocument::instance()->open(url);
    }
    Signatures::instance()->load();

    QVariantMap initial{{QStringLiteral("openError"), openError}};
    if (parser.isSet(sign) && openError.isEmpty() && url.isValid() && !url.isEmpty()) {
        initial.insert(QStringLiteral("startTool"), QStringLiteral("sign"));
    }

    QQmlComponent home(&engine);
    QPointer<QObject> built;
    // Once the event loop runs, which closing or quitting from here needs.
    QMetaObject::invokeMethod(&app, [&]() {
        home.loadFromModule("WildOS.PDF", "Main");
        QObject *object = home.createWithInitialProperties(initial);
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
    }, Qt::QueuedConnection);
    const int code = app.exec();
    // The window goes while the engine is still whole: as the engine's child
    // it went after the QML state, and a dialog left open crashed the app on
    // its way out.
    delete built;
    return code;
}
