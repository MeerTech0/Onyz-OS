#pragma once

#include "inhibitor.h"

#include <QCameraDevice>
#include <QCameraFormat>
#include <QFileSystemWatcher>
#include <QImageCapture>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QSettings>
#include <QUrl>

// What the window cannot do in QML: where shots are kept, the choices kept
// between starts, whether Onyz OS has the camera switched off, and opening
// the last shot in the app for it.
class CameraApp : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Off for every app, by the switch in the taskbar's camera panel.
    Q_PROPERTY(bool switchedOff READ switchedOff NOTIFY blockChanged)
    // Off by Maximum protection, which that switch cannot undo.
    Q_PROPERTY(bool protectedOff READ protectedOff NOTIFY blockChanged)
    Q_PROPERTY(bool microphoneOff READ microphoneOff NOTIFY blockChanged)

    Q_PROPERTY(bool mirror READ mirror WRITE setMirror NOTIFY mirrorChanged)
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY delayChanged)
    Q_PROPERTY(QUrl lastShot READ lastShot NOTIFY lastShotChanged)
    Q_PROPERTY(bool lastIsVideo READ lastIsVideo NOTIFY lastShotChanged)
    Q_PROPERTY(bool recording READ recording WRITE setRecording NOTIFY recordingChanged)

public:
    // No default constructor: QML would make a second one instead of
    // calling create().
    explicit CameraApp(QObject *parent);
    static CameraApp *instance();
    static CameraApp *create(QQmlEngine *, QJSEngine *);

    void setMainWindow(QQuickWindow *window);
    void showMain();

    bool switchedOff() const { return m_switchedOff; }
    bool protectedOff() const { return m_protectedOff; }
    bool microphoneOff() const { return m_microphoneOff; }
    bool mirror() const { return m_mirror; }
    void setMirror(bool mirror);
    int delay() const { return m_delay; }
    void setDelay(int seconds);
    QUrl lastShot() const;
    bool lastIsVideo() const;
    bool recording() const { return m_recording; }
    void setRecording(bool recording);

    // The camera to use of those plugged in: the one chosen last if it is
    // there, otherwise the system's own choice.
    Q_INVOKABLE QCameraDevice pick(const QList<QCameraDevice> &cameras, const QCameraDevice &fallback) const;
    Q_INVOKABLE void choose(const QCameraDevice &camera);
    // The sharpest picture up to 1080p that still moves smoothly.
    Q_INVOKABLE static QCameraFormat formatFor(const QCameraDevice &camera);

    // JPEG at its best quality: QML can read these two but not set them.
    Q_INVOKABLE static void prepare(QImageCapture *capture);

    // Where the next shot goes, or an empty string when its folder cannot
    // be written to.
    Q_INVOKABLE QString nextPhoto() const;
    Q_INVOKABLE QString nextVideo() const;
    // Whether the shot is there; an empty file left by a failure is taken away.
    Q_INVOKABLE bool keep(const QString &path);
    // False when it is no longer there. The one before it takes its place.
    Q_INVOKABLE bool openLast();

    Q_INVOKABLE void switchOn();
    Q_INVOKABLE void openProtection();

Q_SIGNALS:
    void blockChanged();
    void mirrorChanged();
    void delayChanged();
    void lastShotChanged();
    void recordingChanged();

private:
    void checkBlock();
    void findLast();
    void setLast(const QString &path);

    QPointer<QQuickWindow> m_main;
    QFileSystemWatcher m_watcher;
    QSettings m_settings;
    Inhibitor m_inhibitor;
    QString m_last;
    QString m_cameraId;
    QString m_cameraName;
    int m_delay = 0;
    bool m_mirror = true;
    bool m_recording = false;
    bool m_switchedOff = false;
    bool m_protectedOff = false;
    bool m_microphoneOff = false;
};
