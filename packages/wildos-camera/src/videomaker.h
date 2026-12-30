#pragma once

#include <QAudioInput>
#include <QMediaCaptureSession>
#include <QMediaRecorder>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QThreadPool>
#include <QVideoFrame>
#include <QVideoFrameInput>
#include <QVideoSink>

#include <memory>

// Records what a camera's sink shows to an MP4 file. Recording straight
// from the camera would have Qt keep the camera's own colour detail, and
// webcams send JPEG or 4:2:2 pictures: that came out as 10-bit 4:4:4 H.264,
// which phones, browsers and most hardware can't play. So each picture is
// first turned into the ordinary 4:2:0 kind, off the interface's thread.
class VideoMaker : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVideoSink *sink READ sink WRITE setSink NOTIFY sinkChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(int seconds READ seconds NOTIFY secondsChanged)
    // The first picture of the last video, small, as a data: address.
    Q_PROPERTY(QUrl still READ still NOTIFY stillChanged)

public:
    explicit VideoMaker(QObject *parent = nullptr);
    ~VideoMaker() override;

    QVideoSink *sink() const { return m_sink; }
    void setSink(QVideoSink *sink);
    bool recording() const { return m_session != nullptr; }
    int seconds() const { return m_seconds; }
    QUrl still() const { return m_still; }

    Q_INVOKABLE void start(const QString &path, bool withSound);
    Q_INVOKABLE void stop();

Q_SIGNALS:
    void sinkChanged();
    void recordingChanged();
    void secondsChanged();
    void stillChanged();
    void done(const QString &path);

private:
    // One video. The recorder and the frame input go before the session.
    struct Session {
        QMediaCaptureSession capture;
        std::unique_ptr<QAudioInput> sound;
        QVideoFrameInput pictures;
        QMediaRecorder recorder;
        QString path;
    };

    void add(const QVideoFrame &frame);
    void finish();

    QPointer<QVideoSink> m_sink;
    std::shared_ptr<Session> m_session;
    QThreadPool m_pool;
    QUrl m_still;
    int m_pending = 0;
    int m_seconds = 0;
};
