#include "cameraapp.h"

#include <KWindowSystem>

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>
#include <tuple>

namespace
{
CameraApp *s_instance = nullptr;

// The flags camera-mic-block and Maximum protection leave (wildos-branding).
const QString flagsFolder = QStringLiteral("/etc/wildos");
const QString modprobeFolder = QStringLiteral("/etc/modprobe.d");

QString shotsFolder(QStandardPaths::StandardLocation location, const QString &fallback)
{
    QString folder = QStandardPaths::writableLocation(location);
    if (folder.isEmpty()) {
        folder = QDir::home().filePath(fallback);
    }
    return QDir(folder).filePath(QStringLiteral("Camera"));
}

QString photosFolder()
{
    return shotsFolder(QStandardPaths::PicturesLocation, QStringLiteral("Pictures"));
}

QString videosFolder()
{
    return shotsFolder(QStandardPaths::MoviesLocation, QStringLiteral("Videos"));
}

// "Photo 2026-12-28 153012.jpg", named as screenshots are.
QString nextPath(const QString &folder, const QString &kind, const QString &extension)
{
    if (!QDir().mkpath(folder) || !QFileInfo(folder).isWritable()) {
        return QString();
    }
    const QString stem = QDir(folder).filePath(kind + QLatin1Char(' ') + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HHmmss")));
    QString path = stem + QLatin1Char('.') + extension;
    for (int n = 2; QFileInfo::exists(path); ++n) {
        path = stem + QStringLiteral(" (%1).").arg(n) + extension;
    }
    return path;
}
}

CameraApp::CameraApp(QObject *parent)
    : QObject(parent)
    , m_inhibitor(this)
{
    s_instance = this;
    m_cameraId = m_settings.value(QStringLiteral("cameraId")).toString();
    m_cameraName = m_settings.value(QStringLiteral("cameraName")).toString();
    m_mirror = m_settings.value(QStringLiteral("mirror"), true).toBool();
    const int delay = m_settings.value(QStringLiteral("timer"), 0).toInt();
    m_delay = delay == 3 || delay == 10 ? delay : 0;

    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &CameraApp::checkBlock);
    checkBlock();
    findLast();
}

CameraApp *CameraApp::instance()
{
    if (!s_instance) {
        new CameraApp(QCoreApplication::instance());
    }
    return s_instance;
}

CameraApp *CameraApp::create(QQmlEngine *, QJSEngine *)
{
    CameraApp *app = instance();
    QQmlEngine::setObjectOwnership(app, QQmlEngine::CppOwnership);
    return app;
}

void CameraApp::setMainWindow(QQuickWindow *window)
{
    m_main = window;
}

void CameraApp::showMain()
{
    if (!m_main) {
        return;
    }
    m_main->show();
    m_main->raise();
    // A start from the launcher carries an activation token, which lets the
    // window take the focus from the app in front.
    KWindowSystem::updateStartupId(m_main);
    KWindowSystem::activateWindow(m_main);
    m_main->requestActivate();
}

void CameraApp::checkBlock()
{
    // The flags folder may only come with the first flag; until then its
    // parent says when it does.
    const QString flags = QFileInfo::exists(flagsFolder) ? flagsFolder : QStringLiteral("/etc");
    for (const QString &folder : {flags, modprobeFolder}) {
        if (!m_watcher.directories().contains(folder)) {
            m_watcher.addPath(folder);
        }
    }
    const bool switchedOff = QFileInfo::exists(flagsFolder + QStringLiteral("/camera-off"));
    const bool protectedOff = QFileInfo::exists(modprobeFolder + QStringLiteral("/60-wildos-protection-camera.conf"));
    const bool microphoneOff = QFileInfo::exists(flagsFolder + QStringLiteral("/microphone-off"));
    if (switchedOff == m_switchedOff && protectedOff == m_protectedOff && microphoneOff == m_microphoneOff) {
        return;
    }
    m_switchedOff = switchedOff;
    m_protectedOff = protectedOff;
    m_microphoneOff = microphoneOff;
    Q_EMIT blockChanged();
}

void CameraApp::setMirror(bool mirror)
{
    if (mirror == m_mirror) {
        return;
    }
    m_mirror = mirror;
    m_settings.setValue(QStringLiteral("mirror"), mirror);
    Q_EMIT mirrorChanged();
}

void CameraApp::setDelay(int seconds)
{
    if (seconds == m_delay) {
        return;
    }
    m_delay = seconds;
    m_settings.setValue(QStringLiteral("timer"), seconds);
    Q_EMIT delayChanged();
}

void CameraApp::setRecording(bool recording)
{
    if (recording == m_recording) {
        return;
    }
    m_recording = recording;
    m_inhibitor.setActive(recording);
    Q_EMIT recordingChanged();
}

QCameraDevice CameraApp::pick(const QList<QCameraDevice> &cameras, const QCameraDevice &fallback) const
{
    // The id is the device's number, which can go to another camera after a
    // restart, so the name has to match as well.
    const QCameraDevice *sameName = nullptr;
    for (const QCameraDevice &camera : cameras) {
        if (m_cameraName.isEmpty() || camera.description() != m_cameraName) {
            continue;
        }
        if (QString::fromUtf8(camera.id()) == m_cameraId) {
            return camera;
        }
        if (!sameName) {
            sameName = &camera;
        }
    }
    return sameName ? *sameName : fallback;
}

void CameraApp::choose(const QCameraDevice &camera)
{
    m_cameraId = QString::fromUtf8(camera.id());
    m_cameraName = camera.description();
    m_settings.setValue(QStringLiteral("cameraId"), m_cameraId);
    m_settings.setValue(QStringLiteral("cameraName"), m_cameraName);
}

QCameraFormat CameraApp::formatFor(const QCameraDevice &camera)
{
    // Webcams send anything large as JPEG pictures, which are unpacked on the
    // processor: above 1080p that stutters on a small laptop.
    constexpr int most = 1920 * 1080;
    const auto worth = [](const QCameraFormat &format) {
        const int area = format.resolution().width() * format.resolution().height();
        return std::make_tuple(area <= most, qMin(qRound(format.maxFrameRate()), 24), area <= most ? area : -area,
                               format.pixelFormat() != QVideoFrameFormat::Format_Jpeg, format.maxFrameRate());
    };
    const QList<QCameraFormat> formats = camera.videoFormats();
    const auto best = std::max_element(formats.cbegin(), formats.cend(), [&worth](const QCameraFormat &a, const QCameraFormat &b) {
        return worth(a) < worth(b);
    });
    return best == formats.cend() ? QCameraFormat() : *best;
}

void CameraApp::prepare(QImageCapture *capture)
{
    capture->setFileFormat(QImageCapture::JPEG);
    capture->setQuality(QImageCapture::VeryHighQuality);
}

QString CameraApp::nextPhoto() const
{
    return nextPath(photosFolder(), QStringLiteral("Photo"), QStringLiteral("jpg"));
}

QString CameraApp::nextVideo() const
{
    return nextPath(videosFolder(), QStringLiteral("Video"), QStringLiteral("mp4"));
}

bool CameraApp::keep(const QString &path)
{
    const QFileInfo file(path);
    if (!file.exists()) {
        return false;
    }
    if (file.size() == 0) {
        QFile::remove(path);
        return false;
    }
    setLast(path);
    return true;
}

QUrl CameraApp::lastShot() const
{
    return m_last.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_last);
}

bool CameraApp::lastIsVideo() const
{
    return m_last.endsWith(QLatin1String(".mp4"));
}

void CameraApp::setLast(const QString &path)
{
    if (path == m_last) {
        return;
    }
    m_last = path;
    Q_EMIT lastShotChanged();
}

void CameraApp::findLast()
{
    QFileInfoList shots = QDir(photosFolder()).entryInfoList({QStringLiteral("Photo *.jpg")}, QDir::Files, QDir::Time);
    shots += QDir(videosFolder()).entryInfoList({QStringLiteral("Video *.mp4")}, QDir::Files, QDir::Time);
    const auto newest = std::max_element(shots.cbegin(), shots.cend(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() < b.lastModified();
    });
    setLast(newest == shots.cend() ? QString() : newest->absoluteFilePath());
}

bool CameraApp::openLast()
{
    if (!QFileInfo::exists(m_last)) {
        findLast();
        return false;
    }
    return QDesktopServices::openUrl(lastShot());
}

void CameraApp::switchOn()
{
    // The same switch as the one in the taskbar's panel, and it asks for the
    // password in the same way.
    QProcess::startDetached(QStringLiteral("pkexec"),
                            {QStringLiteral("/usr/libexec/wildos/camera-mic-block"), QStringLiteral("unblock"), QStringLiteral("camera")});
}

void CameraApp::openProtection()
{
    QProcess::startDetached(QStringLiteral("wildos-settings"), {QStringLiteral("--page"), QStringLiteral("advancedprotection")});
}
