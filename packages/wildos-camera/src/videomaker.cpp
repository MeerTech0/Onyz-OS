#include "videomaker.h"

#include <QBuffer>
#include <QImage>
#include <QMediaFormat>
#include <QVideoFrameFormat>

namespace
{
// RGB to 4:2:0 in BT.709 with the usual limited range, in 8-bit fixed point.
QVideoFrame fromImage(const QImage &source)
{
    const QImage image = source.convertToFormat(QImage::Format_RGB32);
    const int width = image.width() & ~1;
    const int height = image.height() & ~1;
    QVideoFrameFormat format(QSize(width, height), QVideoFrameFormat::Format_YUV420P);
    format.setColorSpace(QVideoFrameFormat::ColorSpace_BT709);
    format.setColorTransfer(QVideoFrameFormat::ColorTransfer_BT709);
    format.setColorRange(QVideoFrameFormat::ColorRange_Video);
    QVideoFrame frame(format);
    if (width == 0 || height == 0 || !frame.map(QVideoFrame::WriteOnly)) {
        return QVideoFrame();
    }
    for (int y = 0; y < height; ++y) {
        const auto *in = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        uchar *out = frame.bits(0) + qsizetype(y) * frame.bytesPerLine(0);
        for (int x = 0; x < width; ++x) {
            out[x] = uchar(((47 * qRed(in[x]) + 157 * qGreen(in[x]) + 16 * qBlue(in[x]) + 128) >> 8) + 16);
        }
    }
    for (int y = 0; y < height; y += 2) {
        const auto *a = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        const auto *b = reinterpret_cast<const QRgb *>(image.constScanLine(y + 1));
        uchar *u = frame.bits(1) + qsizetype(y / 2) * frame.bytesPerLine(1);
        uchar *v = frame.bits(2) + qsizetype(y / 2) * frame.bytesPerLine(2);
        for (int x = 0; x < width; x += 2) {
            const int red = qRed(a[x]) + qRed(a[x + 1]) + qRed(b[x]) + qRed(b[x + 1]);
            const int green = qGreen(a[x]) + qGreen(a[x + 1]) + qGreen(b[x]) + qGreen(b[x + 1]);
            const int blue = qBlue(a[x]) + qBlue(a[x + 1]) + qBlue(b[x]) + qBlue(b[x + 1]);
            u[x / 2] = uchar(((-26 * red - 86 * green + 112 * blue + 512) >> 10) + 128);
            v[x / 2] = uchar(((112 * red - 102 * green - 10 * blue + 512) >> 10) + 128);
        }
    }
    frame.unmap();
    return frame;
}

// YUYV and UYVY, what webcams send when it is not JPEG: every second row of
// colour is averaged into the one above.
QVideoFrame fromPacked(QVideoFrame &source)
{
    const int luma = source.pixelFormat() == QVideoFrameFormat::Format_YUYV ? 0 : 1;
    const int chroma = 1 - luma;
    const int width = source.width() & ~1;
    const int height = source.height() & ~1;
    QVideoFrameFormat format(QSize(width, height), QVideoFrameFormat::Format_YUV420P);
    format.setColorSpace(source.surfaceFormat().colorSpace());
    format.setColorTransfer(source.surfaceFormat().colorTransfer());
    format.setColorRange(source.surfaceFormat().colorRange());
    QVideoFrame frame(format);
    if (width == 0 || height == 0 || !frame.map(QVideoFrame::WriteOnly)) {
        return QVideoFrame();
    }
    const qsizetype stride = source.bytesPerLine(0);
    for (int y = 0; y < height; ++y) {
        const uchar *in = source.bits(0) + y * stride;
        uchar *out = frame.bits(0) + qsizetype(y) * frame.bytesPerLine(0);
        for (int x = 0; x < width; ++x) {
            out[x] = in[2 * x + luma];
        }
    }
    for (int y = 0; y < height; y += 2) {
        const uchar *a = source.bits(0) + y * stride + chroma;
        const uchar *b = a + stride;
        uchar *u = frame.bits(1) + qsizetype(y / 2) * frame.bytesPerLine(1);
        uchar *v = frame.bits(2) + qsizetype(y / 2) * frame.bytesPerLine(2);
        for (int x = 0; x < width / 2; ++x) {
            u[x] = uchar((a[4 * x] + b[4 * x] + 1) >> 1);
            v[x] = uchar((a[4 * x + 2] + b[4 * x + 2] + 1) >> 1);
        }
    }
    frame.unmap();
    return frame;
}

QImage imageOf(QVideoFrame &frame)
{
    if (frame.pixelFormat() != QVideoFrameFormat::Format_Jpeg) {
        return frame.toImage();
    }
    if (!frame.map(QVideoFrame::ReadOnly)) {
        return QImage();
    }
    const QImage image = QImage::fromData(QByteArrayView(frame.bits(0), frame.mappedBytes(0)), "JPG");
    frame.unmap();
    return image;
}

QVideoFrame ordinary(QVideoFrame source)
{
    QVideoFrame frame;
    switch (source.pixelFormat()) {
    case QVideoFrameFormat::Format_YUV420P:
    case QVideoFrameFormat::Format_YV12:
    case QVideoFrameFormat::Format_NV12:
    case QVideoFrameFormat::Format_NV21:
        return source;
    case QVideoFrameFormat::Format_YUYV:
    case QVideoFrameFormat::Format_UYVY:
        if (source.map(QVideoFrame::ReadOnly)) {
            frame = fromPacked(source);
            source.unmap();
        }
        break;
    default:
        frame = fromImage(imageOf(source));
    }
    frame.setStartTime(source.startTime());
    frame.setEndTime(source.endTime());
    return frame;
}
}

VideoMaker::VideoMaker(QObject *parent)
    : QObject(parent)
{
    // One at a time keeps the pictures in order.
    m_pool.setMaxThreadCount(1);
}

VideoMaker::~VideoMaker()
{
    m_pool.waitForDone();
}

void VideoMaker::setSink(QVideoSink *sink)
{
    if (sink == m_sink) {
        return;
    }
    m_sink = sink;
    Q_EMIT sinkChanged();
}

void VideoMaker::start(const QString &path, bool withSound)
{
    if (m_session || !m_sink) {
        return;
    }
    QVideoFrame first = m_sink->videoFrame();
    const QImage picture = imageOf(first).scaledToHeight(96, Qt::SmoothTransformation);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    picture.save(&buffer, "JPG", 85);
    m_still = QUrl(QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(bytes.toBase64()));
    Q_EMIT stillChanged();

    m_session = std::make_shared<Session>();
    m_session->path = path;
    m_session->capture.setVideoFrameInput(&m_session->pictures);
    if (withSound) {
        m_session->sound = std::make_unique<QAudioInput>();
        m_session->capture.setAudioInput(m_session->sound.get());
    }
    QMediaRecorder &recorder = m_session->recorder;
    m_session->capture.setRecorder(&recorder);
    QMediaFormat format(QMediaFormat::MPEG4);
    format.setVideoCodec(QMediaFormat::VideoCodec::H264);
    format.setAudioCodec(QMediaFormat::AudioCodec::AAC);
    recorder.setMediaFormat(format);
    recorder.setQuality(QMediaRecorder::HighQuality);
    recorder.setOutputLocation(QUrl::fromLocalFile(path));
    connect(&recorder, &QMediaRecorder::durationChanged, this, [this](qint64 duration) {
        if (m_seconds != int(duration / 1000)) {
            m_seconds = int(duration / 1000);
            Q_EMIT secondsChanged();
        }
    });
    connect(&recorder, &QMediaRecorder::recorderStateChanged, this, [this](QMediaRecorder::RecorderState state) {
        if (state == QMediaRecorder::StoppedState) {
            finish();
        }
    });
    connect(&recorder, &QMediaRecorder::errorOccurred, this, [this](QMediaRecorder::Error, const QString &message) {
        qWarning().noquote() << "Video:" << message;
        stop();
    });
    m_seconds = 0;
    m_pending = 0;
    Q_EMIT secondsChanged();
    Q_EMIT recordingChanged();
    connect(m_sink, &QVideoSink::videoFrameChanged, this, &VideoMaker::add);
    recorder.record();
}

void VideoMaker::add(const QVideoFrame &frame)
{
    // A PC too slow to keep up loses a picture here and there, not memory.
    if (!m_session || !frame.isValid() || m_pending >= 4) {
        return;
    }
    ++m_pending;
    const std::weak_ptr<Session> session = m_session;
    m_pool.start([this, frame, session] {
        const QVideoFrame made = ordinary(frame);
        QMetaObject::invokeMethod(this, [this, made, session] {
            const std::shared_ptr<Session> current = session.lock();
            if (!current || current != m_session) {
                return;
            }
            --m_pending;
            if (made.isValid()) {
                current->pictures.sendVideoFrame(made);
            }
        }, Qt::QueuedConnection);
    });
}

void VideoMaker::stop()
{
    if (!m_session) {
        return;
    }
    if (m_sink) {
        disconnect(m_sink, &QVideoSink::videoFrameChanged, this, &VideoMaker::add);
    }
    if (m_session->recorder.recorderState() == QMediaRecorder::StoppedState) {
        finish();
    } else {
        m_session->recorder.stop();
    }
}

void VideoMaker::finish()
{
    if (!m_session) {
        return;
    }
    if (m_sink) {
        disconnect(m_sink, &QVideoSink::videoFrameChanged, this, &VideoMaker::add);
    }
    const std::shared_ptr<Session> session = std::exchange(m_session, nullptr);
    session->recorder.disconnect(this);
    // Called from the recorder's own signal: it goes once that has returned.
    QMetaObject::invokeMethod(this, [session] {}, Qt::QueuedConnection);
    // The window may let go of this object once it stops recording, so the
    // news of the file comes first.
    Q_EMIT done(session->path);
    Q_EMIT recordingChanged();
}
