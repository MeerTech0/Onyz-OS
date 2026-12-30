// Convert to, in the file menu: a copy of each picture as JPG, PNG or WebP
// beside the original, with what Qt already reads and writes (#675).

#include "fileops.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QMetaObject>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrentRun>

namespace
{
// "jpeg" and "jpg" are one format.
QString pictureFormat(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("jpeg") || suffix == QLatin1String("jpe") || suffix == QLatin1String("jfif") ? QStringLiteral("jpg") : suffix;
}

bool writePicture(const QString &from, const QString &to, const QByteArray &format)
{
    // Room for a 200 megapixel photo; Qt stops at 256 MB on its own.
    if (QImageReader::allocationLimit() < 1024) {
        QImageReader::setAllocationLimit(1024);
    }
    QImageReader reader(from);
    // By its contents: a WebP named .jpg is common from the web.
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull()) {
        return false;
    }
    if (format == "jpg") {
        // JPG has no see-through parts and is read as sRGB nearly everywhere.
        if (image.hasAlphaChannel()) {
            QImage flat(image.size(), QImage::Format_RGB32);
            flat.setColorSpace(image.colorSpace());
            flat.fill(Qt::white);
            QPainter painter(&flat);
            painter.drawImage(0, 0, image);
            painter.end();
            image = flat;
        }
        if (image.colorSpace().isValid() && image.colorSpace() != QColorSpace(QColorSpace::SRgb)) {
            image = image.convertedToColorSpace(QColorSpace::SRgb, QImage::Format_RGB32);
        }
    }
    // Nothing is left behind if it can't be finished, and a file that took
    // the name meanwhile is not replaced.
    QSaveFile file(to);
    if (image.isNull() || !file.open(QIODevice::WriteOnly)) {
        return false;
    }
    QImageWriter writer(&file, format);
    if (format != "png") {
        writer.setQuality(92);
    }
    if (!writer.write(image) || QFileInfo::exists(to)) {
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        return false;
    }
    // The date taken, the camera and the place, without which Gallery would
    // sort the copy under today. The picture is already the right way up.
    const QString exiftool = QStandardPaths::findExecutable(QStringLiteral("exiftool"));
    if (!exiftool.isEmpty()) {
        QProcess copy;
        copy.start(exiftool, {QStringLiteral("-q"), QStringLiteral("-q"), QStringLiteral("-overwrite_original"), QStringLiteral("-TagsFromFile"), from,
                              QStringLiteral("-EXIF:all"), QStringLiteral("-GPS:all"), QStringLiteral("-XMP:all"), QStringLiteral("--Orientation"),
                              QStringLiteral("--ThumbnailImage"), QStringLiteral("--"), to});
        copy.waitForFinished(15000);
    }
    // No easier for others to open than the original.
    QFile::setPermissions(to, QFile::permissions(from) | QFile::ReadOwner | QFile::WriteOwner);
    return true;
}
}

QStringList FileOps::pictureTargets(const QList<QUrl> &urls) const
{
    static const QSet<QByteArray> readable = [] {
        const QList<QByteArray> all = QImageReader::supportedImageFormats();
        return QSet<QByteArray>(all.cbegin(), all.cend());
    }();
    static const QSet<QByteArray> writable = [] {
        const QList<QByteArray> all = QImageWriter::supportedImageFormats();
        return QSet<QByteArray>(all.cbegin(), all.cend());
    }();
    // Drawings and documents Qt can also show, which are not photos to copy.
    static const QSet<QString> not_pictures = {QStringLiteral("pdf"), QStringLiteral("svg"), QStringLiteral("svgz"), QStringLiteral("eps"),
                                               QStringLiteral("epsf"), QStringLiteral("epsi"), QStringLiteral("ani"), QStringLiteral("cur")};
    QSet<QString> have;
    for (const QUrl &url : urls) {
        const QString format = pictureFormat(url.toLocalFile());
        if (!url.isLocalFile() || not_pictures.contains(format) || !readable.contains(format.toLatin1()) || QFileInfo(url.toLocalFile()).isDir()) {
            return {};
        }
        have.insert(format);
    }
    QStringList targets;
    for (const QString &format : {QStringLiteral("jpg"), QStringLiteral("png"), QStringLiteral("webp")}) {
        // One already in that format has nothing to become.
        if (!have.isEmpty() && writable.contains(format.toLatin1()) && !(have.size() == 1 && have.contains(format))) {
            targets.append(format);
        }
    }
    return targets;
}

void FileOps::convertPictures(const QList<QUrl> &urls, const QString &format)
{
    if (!pictureTargets(urls).contains(format)) {
        return;
    }
    QPointer<FileOps> self(this);
    (void)QtConcurrent::run([urls, format, self] {
        QList<QUrl> made;
        QStringList failed;
        for (const QUrl &url : urls) {
            const QString from = url.toLocalFile();
            const QFileInfo info(from);
            if (pictureFormat(from) == format) {
                continue;
            }
            const QString base = info.absolutePath() + QLatin1Char('/') + info.completeBaseName();
            QString to = base + QLatin1Char('.') + format;
            for (int n = 2; QFileInfo::exists(to); ++n) {
                to = QStringLiteral("%1 (%2).%3").arg(base).arg(n).arg(format);
            }
            if (writePicture(from, to, format.toLatin1())) {
                made.append(QUrl::fromLocalFile(to));
            } else {
                failed.append(info.fileName());
            }
        }
        QMetaObject::invokeMethod(qApp, [self, urls, made, failed] {
            if (!self) {
                return;
            }
            if (!made.isEmpty()) {
                Q_EMIT self->created(urls.constFirst().adjusted(QUrl::RemoveFilename | QUrl::StripTrailingSlash), made, false);
            }
            if (!failed.isEmpty()) {
                Q_EMIT self->failed(QCoreApplication::translate("FileOps", "Could not convert %1.").arg(failed.join(QStringLiteral(", "))));
            }
        });
    });
}
