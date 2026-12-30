#include <KWindowSystem>

#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTemporaryFile>
#include <QTimer>

namespace
{
const QString serviceName = QStringLiteral("org.wildos.TaskManager");
const QString objectPath = QStringLiteral("/TaskManager");

QDBusMessage kwin(const QString &path, const QString &interface, const QString &method, const QVariantList &arguments = {})
{
    auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), path, interface, method);
    message.setArguments(arguments);
    return message;
}

// KWin only brings a window forward for an activation token from the app the
// person was using, and the Ctrl+Alt+Del screen, which closes as it starts
// Task Manager, has none to give: an open Task Manager stayed minimised or
// buried (D674). KWin itself is asked instead, for this process's window only.
void bringForward()
{
    const QString scripting = QStringLiteral("org.kde.kwin.Scripting");
    const QString path = QStringLiteral("/Scripting");
    auto file = new QTemporaryFile(QDir::temp().filePath(QStringLiteral("wildos-taskmanager-XXXXXX.js")));
    if (!file->open()) {
        delete file;
        return;
    }
    file->write(QStringLiteral("for (const w of workspace.windowList()) {\n"
                               "    if (w.pid === %1 && w.normalWindow && !w.transient) {\n"
                               "        w.minimized = false;\n"
                               "        workspace.activeWindow = w;\n"
                               "        workspace.raiseWindow(w);\n"
                               "    }\n"
                               "}\n")
                    .arg(QCoreApplication::applicationPid())
                    .toUtf8());
    file->flush();
    // A name of its own each time, so one still unloading is never in the
    // way. KWin numbers scripts by how many are loaded, so two can share a
    // number and running ours by it could run the other one instead: start
    // runs whichever are loaded and not running yet.
    const QString plugin = QFileInfo(file->fileName()).completeBaseName();
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.asyncCall(kwin(path, scripting, QStringLiteral("loadScript"), {file->fileName(), plugin}));
    bus.asyncCall(kwin(path, scripting, QStringLiteral("start")));
    // KWin reads the file when the script runs.
    QTimer::singleShot(2000, qApp, [file, path, scripting, plugin] {
        QDBusConnection::sessionBus().asyncCall(kwin(path, scripting, QStringLiteral("unloadScript"), {plugin}));
        delete file;
    });
}
}

// Ctrl+Shift+Esc a second time brings the open Task Manager forward, on the
// page asked for, instead of opening another, as Windows does.
class Remote : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wildos.TaskManager")

public:
    explicit Remote(QQmlApplicationEngine *engine)
        : QObject(engine)
        , m_engine(engine)
    {
    }

public Q_SLOTS:
    Q_SCRIPTABLE void show(const QString &page)
    {
        show(page, QString());
    }

    // token: the second launch's XDG activation token, so the window that
    // is already open comes to the front on Wayland instead of only
    // marking its taskbar button.
    Q_SCRIPTABLE void show(const QString &page, const QString &token)
    {
        const auto roots = m_engine->rootObjects();
        if (roots.isEmpty()) {
            return;
        }
        QObject *root = roots.constFirst();
        if (!page.isEmpty()) {
            QMetaObject::invokeMethod(root, "showPage", Q_ARG(QVariant, page));
        }
        if (auto window = qobject_cast<QQuickWindow *>(root)) {
            if (window->visibility() == QWindow::Minimized) {
                window->showNormal();
            }
            window->show();
            window->raise();
            if (KWindowSystem::isPlatformWayland()) {
                if (!token.isEmpty()) {
                    KWindowSystem::setCurrentXdgActivationToken(token);
                }
                KWindowSystem::activateWindow(window);
                bringForward();
            } else {
                window->requestActivate();
            }
        }
    }

private:
    QQmlApplicationEngine *m_engine;
};

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("wildos-taskmanager"));
    app.setOrganizationDomain(QStringLiteral("wildos.io"));
    app.setApplicationDisplayName(QStringLiteral("Task Manager"));
    app.setApplicationVersion(QStringLiteral(WILDOS_TASKMANAGER_VERSION));
    app.setDesktopFileName(QStringLiteral("org.wildos.taskmanager"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("org.wildos.taskmanager")));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Onyz OS Task Manager"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption pageOption(QStringLiteral("page"),
                                  QStringLiteral("Open on this page: processes, performance, startup, windowsapps, services or settings. performance/<resource> (cpu, memory, gpu, network, disk-system) picks the resource."),
                                  QStringLiteral("page"));
    parser.addOption(pageOption);
    parser.process(app);
    const QString page = parser.value(pageOption);

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface()->isServiceRegistered(serviceName)) {
        auto message = QDBusMessage::createMethodCall(serviceName, objectPath, serviceName, QStringLiteral("show"));
        message << page << QString::fromUtf8(qgetenv("XDG_ACTIVATION_TOKEN"));
        bus.call(message, QDBus::Block, 5000);
        return 0;
    }

    QQuickStyle::setStyle(QStringLiteral("Basic"));
    // The window draws its own title bar and rounded glass sheet.
    QQuickWindow::setDefaultAlphaBuffer(true);

    QQmlApplicationEngine engine;
    engine.setInitialProperties({{QStringLiteral("requestedPage"), page}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] {
        QCoreApplication::exit(1);
    }, Qt::QueuedConnection);
    engine.loadFromModule("WildOS.TaskManager", "Main");

    if (bus.isConnected()) {
        bus.registerObject(objectPath, new Remote(&engine), QDBusConnection::ExportScriptableSlots);
        bus.registerService(serviceName);
    }
    return app.exec();
}

#include "main.moc"
