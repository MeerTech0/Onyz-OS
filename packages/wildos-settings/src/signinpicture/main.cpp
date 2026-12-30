// signin-picture: carries the picture of whoever signs out to the sign-in
// screen: the lock screen's if they chose one, their desktop background
// otherwise (#613).
//
//   signin-picture export STAMP > stream
//       Run as the account. Prints nothing and exits 3 when the sign-in
//       screen already has this picture (STAMP), 4 when it should show the
//       Onyz OS one.
//   signin-picture import DIR < stream
//       Run as the sddm user. Writes DIR/signin.jpg and DIR/signin.stamp.
//
// The sign-in screen can't read a home folder, and a picture is untrusted.
// It is opened only by export, with the account's own rights. What crosses
// is plain pixels of a checked size, which import makes a new file from.

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QSaveFile>
#include <QUrl>

#include <cstdio>
#include <sys/resource.h>

namespace
{
constexpr int maxWidth = 3840;
constexpr int maxHeight = 2400;
constexpr int stampLength = 40;
const QByteArray magic = QByteArrayLiteral("wildos-signin-1");
const QString stock = QStringLiteral("/usr/share/wallpapers/WildOS/");

QString plain(const QString &value)
{
    return value.startsWith(QLatin1String("file:")) ? QUrl(value).toLocalFile() : value;
}

// A wallpaper package is a folder with the same picture in several sizes.
QString pictureFile(const QString &path)
{
    if (!QFileInfo(path).isDir()) {
        return path;
    }
    const QFileInfoList sizes = QDir(path + QStringLiteral("/contents/images")).entryInfoList(QDir::Files);
    QString best;
    qint64 most = 0;
    for (const QFileInfo &info : sizes) {
        const QSize size = QImageReader(info.filePath()).size();
        const qint64 pixels = qint64(size.width()) * size.height();
        if (pixels > most) {
            most = pixels;
            best = info.filePath();
        }
    }
    return best;
}

QString lockPicture()
{
    const auto config = KSharedConfig::openConfig(QStringLiteral("kscreenlockerrc"));
    return plain(config->group(QStringLiteral("Greeter"))
                     .group(QStringLiteral("Wallpaper"))
                     .group(QStringLiteral("org.kde.image"))
                     .group(QStringLiteral("General"))
                     .readEntry("Image", QString()));
}

QString desktopPicture()
{
    const auto config = KSharedConfig::openConfig(QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc"), KConfig::SimpleConfig);
    const KConfigGroup containments = config->group(QStringLiteral("Containments"));
    QString found;
    int foundScreen = -1;
    for (const QString &name : containments.groupList()) {
        const KConfigGroup desktop = containments.group(name);
        const QString plugin = desktop.readEntry("wallpaperplugin", QString());
        const int screen = desktop.readEntry("lastScreen", -1);
        // Panels can name a wallpaper plugin too; the first screen's desktop
        // wins.
        if (desktop.readEntry("plugin", QString()) == QLatin1String("org.kde.panel") || plugin.isEmpty() || screen < 0 || (foundScreen >= 0 && screen >= foundScreen)) {
            continue;
        }
        const KConfigGroup wallpaper = desktop.group(QStringLiteral("Wallpaper"));
        QString image = wallpaper.group(plugin).group(QStringLiteral("General")).readEntry("Image", QString());
        if (image.isEmpty()) {
            image = wallpaper.group(QStringLiteral("org.kde.image")).group(QStringLiteral("General")).readEntry("Image", QString());
        }
        if (!image.isEmpty()) {
            found = plain(image);
            foundScreen = screen;
        }
    }
    return found;
}

bool isStock(const QString &path)
{
    return path.isEmpty() || (path + QLatin1Char('/')).startsWith(stock);
}

int exportPicture(const QByteArray &have)
{
    QString path = lockPicture();
    if (isStock(path) || !QFileInfo::exists(path)) {
        path = desktopPicture();
    }
    if (isStock(path)) {
        return 4;
    }
    const QString file = pictureFile(path);
    const QFileInfo info(file);
    if (file.isEmpty() || !info.isFile()) {
        return 4;
    }
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(info.canonicalFilePath().toUtf8());
    hash.addData(QByteArray::number(info.lastModified().toMSecsSinceEpoch()));
    hash.addData(QByteArray::number(info.size()));
    const QByteArray stamp = hash.result().toHex();
    if (stamp == have) {
        return 3;
    }
    QImageReader reader(file);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid() && (size.width() > maxWidth || size.height() > maxHeight)) {
        reader.setScaledSize(size.scaled(maxWidth, maxHeight, Qt::KeepAspectRatio));
    }
    QImage image = reader.read();
    if (image.isNull()) {
        return 4;
    }
    if (image.width() > maxWidth || image.height() > maxHeight) {
        image = image.scaled(maxWidth, maxHeight, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    image = image.convertToFormat(QImage::Format_RGB888);
    QFile out;
    if (image.isNull() || !out.open(stdout, QIODevice::WriteOnly)) {
        return 1;
    }
    out.write(magic + ' ' + stamp + ' ' + QByteArray::number(image.width()) + ' ' + QByteArray::number(image.height()) + '\n');
    const qint64 row = qint64(image.width()) * 3;
    for (int y = 0; y < image.height(); ++y) {
        if (out.write(reinterpret_cast<const char *>(image.constScanLine(y)), row) != row) {
            return 1;
        }
    }
    return out.flush() ? 0 : 1;
}

int importPicture(const QString &folder)
{
    QFile in;
    if (!in.open(stdin, QIODevice::ReadOnly)) {
        return 1;
    }
    const QByteArray line = in.readLine(128);
    if (!line.endsWith('\n')) {
        return 1;
    }
    const QList<QByteArray> head = line.chopped(1).split(' ');
    if (head.size() != 4 || head[0] != magic || head[1].size() != stampLength || QByteArray::fromHex(head[1]).toHex() != head[1]) {
        return 1;
    }
    const int width = head[2].toInt();
    const int height = head[3].toInt();
    if (width < 1 || height < 1 || width > maxWidth || height > maxHeight) {
        return 1;
    }
    QImage image(width, height, QImage::Format_RGB888);
    if (image.isNull()) {
        return 1;
    }
    const qint64 row = qint64(width) * 3;
    for (int y = 0; y < height; ++y) {
        if (in.read(reinterpret_cast<char *>(image.scanLine(y)), row) != row) {
            return 1;
        }
    }
    if (!QDir().mkpath(folder)) {
        return 1;
    }
    QSaveFile picture(folder + QStringLiteral("/signin.jpg"));
    if (!picture.open(QIODevice::WriteOnly) || !image.save(&picture, "JPG", 92) || !picture.commit()) {
        return 1;
    }
    QSaveFile stamp(folder + QStringLiteral("/signin.stamp"));
    return stamp.open(QIODevice::WriteOnly) && stamp.write(head[1]) == stampLength && stamp.commit() ? 0 : 1;
}
}

int main(int argc, char **argv)
{
    // A broken or enormous picture ends this program and nothing else.
    const rlimit memory{1536ul * 1024 * 1024, 1536ul * 1024 * 1024};
    setrlimit(RLIMIT_AS, &memory);
    const rlimit seconds{10, 10};
    setrlimit(RLIMIT_CPU, &seconds);

    QCoreApplication app(argc, argv);
    const QStringList arguments = app.arguments();
    if (arguments.size() == 3 && arguments[1] == QLatin1String("export")) {
        return exportPicture(arguments[2].toLatin1());
    }
    if (arguments.size() == 3 && arguments[1] == QLatin1String("import")) {
        return importPicture(arguments[2]);
    }
    fprintf(stderr, "usage: signin-picture export STAMP | import DIR\n");
    return 2;
}
