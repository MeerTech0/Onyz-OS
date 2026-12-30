#include "signinpage.h"
#include "netshared.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QUrl>

#include <array>

namespace
{
const QString managerPath = QStringLiteral("/org/freedesktop/NetworkManager");
const QString managerInterface = QStringLiteral("org.freedesktop.NetworkManager");
const QStringList types{QStringLiteral("802-11-wireless"), QStringLiteral("802-3-ethernet")};
const QString checkFile = QStringLiteral("/run/NetworkManager/conf.d/90-wildos-sign-in.conf");

// A network can take a moment to start passing anything on.
constexpr std::array retries{2000, 4000, 8000, 15000, 30000};
// How often to look whether the person has signed in.
constexpr int waiting = 5000;
constexpr int waitingLong = 30000;
constexpr qint64 longAfter = 10 * 60 * 1000;
constexpr int signInLongest = 10 * 60 * 1000;
// Kept while a network is on its own servers, so this service puts it back
// even after it was started again in the middle.
const QString plainFile = QStringLiteral("/run/wildos/sign-in-dns");

void nmcli(const QStringList &args)
{
    QProcess process;
    process.start(QStringLiteral("nmcli"), args);
    if (!process.waitForFinished(15000) || process.exitCode() != 0) {
        qWarning() << "sign-in page:" << args << process.readAllStandardError().trimmed();
    }
}

QStringList resolveTo(const QString &address)
{
    const QUrl url(address);
    return {QStringLiteral("--resolve"), url.host() + QStringLiteral(":%1:").arg(url.port(url.scheme() == QLatin1String("https") ? 443 : 80)) + NetShared::signInServer};
}
}

SignInPage::SignInPage(QObject *parent)
    : QObject(parent)
    , m_shown(QFile::exists(checkFile))
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(200);
    connect(&m_soon, &QTimer::timeout, this, &SignInPage::look);
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &SignInPage::ask);
    m_plainLongest.setSingleShot(true);
    m_plainLongest.setInterval(signInLongest);
    connect(&m_plainLongest, &QTimer::timeout, this, &SignInPage::encryptedDns);
    QFile left(plainFile);
    if (left.open(QIODevice::ReadOnly)) {
        m_plain = QString::fromUtf8(left.readAll()).trimmed();
        encryptedDns();
    }

    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(NetShared::nmService, managerPath, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"), this,
                SLOT(managerChanged(QString, QVariantMap, QStringList)));
    auto watcher = new QDBusServiceWatcher(NetShared::nmService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, &m_soon, qOverload<>(&QTimer::start));

    const QString folder = NetShared::signInOffFile.section(QLatin1Char('/'), 0, -2);
    QDir().mkpath(folder);
    m_files.addPath(folder);
    connect(&m_files, &QFileSystemWatcher::directoryChanged, &m_soon, qOverload<>(&QTimer::start));
    m_soon.start();
}

void SignInPage::managerChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    if (interface == managerInterface && (changed.contains(QStringLiteral("PrimaryConnection")) || changed.contains(QStringLiteral("PrimaryConnectionType")))) {
        m_soon.start();
    }
}

void SignInPage::look()
{
    QDBusMessage call = QDBusMessage::createMethodCall(NetShared::nmService, managerPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                       QStringLiteral("GetAll"));
    call << managerInterface;
    const QDBusReply<QVariantMap> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 3000);
    const QVariantMap manager = reply.isValid() ? reply.value() : QVariantMap();

    QString network;
    // A check somebody set up for NetworkManager themselves is left to it.
    const bool theirs = !m_shown && !manager.value(QStringLiteral("ConnectivityCheckUri")).toString().isEmpty();
    if (!theirs && !QFile::exists(NetShared::signInOffFile) && types.contains(manager.value(QStringLiteral("PrimaryConnectionType")).toString())) {
        network = manager.value(QStringLiteral("PrimaryConnection")).value<QDBusObjectPath>().path();
    }
    if (network == m_network && (!network.isEmpty() || !m_shown)) {
        return;
    }
    // Started again while a sign-in page was in the way: it stays shown
    // until the first answer.
    const bool resumed = m_network.isEmpty() && m_shown && !network.isEmpty();
    m_network = network;
    encryptedDns();
    stop();
    if (!resumed) {
        clear();
    }
    if (!network.isEmpty()) {
        m_since.start();
        ask();
    }
}

void SignInPage::stop()
{
    m_again.stop();
    m_silent = 0;
    if (m_asking) {
        m_asking->disconnect(this);
        connect(m_asking, &QProcess::finished, m_asking, &QObject::deleteLater);
        m_asking->kill();
        m_asking = nullptr;
    }
}

// Whoever is in between writes the answer, so nothing reads it as root, and
// nothing about this computer goes along with the question.
QProcess *SignInPage::curl(const QStringList &args)
{
    auto process = new QProcess(this);
    process->setStandardErrorFile(QProcess::nullDevice());
    process->start(QStringLiteral("setpriv"),
                   QStringList{QStringLiteral("--reuid=65534"), QStringLiteral("--regid=65534"), QStringLiteral("--clear-groups"),
                               QStringLiteral("--no-new-privs"), QStringLiteral("--inh-caps=-all"), QStringLiteral("curl"), QStringLiteral("-q"),
                               QStringLiteral("--silent"), QStringLiteral("--noproxy"), QStringLiteral("*"), QStringLiteral("--user-agent"), QString()}
                       + args);
    m_asking = process;
    // finished never comes from a program that could not start.
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && process == m_asking) {
            m_asking = nullptr;
            process->deleteLater();
            settle(Nothing);
        }
    });
    return process;
}

SignInPage::Answer SignInPage::read(int status, const QString &location, const QString &managerStatus, const QString &host)
{
    if (status == 204 || managerStatus.compare(QLatin1String("online"), Qt::CaseInsensitive) == 0) {
        return Internet;
    }
    if (status >= 300 && status < 400) {
        const QUrl target(location);
        return target.scheme() == QLatin1String("https") && target.host().compare(host, Qt::CaseInsensitive) == 0 ? Internet : SomebodyElse;
    }
    // An error is what a proxy or the server itself gives when it is ill.
    return status == 511 || (status >= 200 && status < 300) ? SomebodyElse : Nothing;
}

void SignInPage::ask()
{
    if (m_asking) {
        return;
    }
    QProcess *process = curl(resolveTo(NetShared::signInAddress) + QStringList{QStringLiteral("--max-time"), QStringLiteral("15"), QStringLiteral("--output"), QStringLiteral("/dev/null"),
                              QStringLiteral("--write-out"), QStringLiteral("%{http_code}\n%header{location}\n%header{x-networkmanager-status}\n"),
                              NetShared::signInAddress});
    connect(process, &QProcess::finished, this, [this, process] {
        const QStringList said = QString::fromUtf8(process->readAllStandardOutput()).split(QLatin1Char('\n'));
        process->deleteLater();
        m_asking = nullptr;
        const Answer answer = read(said.value(0).toInt(), said.value(1).trimmed(), said.value(2).trimmed(), QUrl(NetShared::signInAddress).host());
        if (answer == SomebodyElse) {
            confirm();
        } else {
            settle(answer);
        }
    });
}

// Work and school networks, and some internet providers, put their own page
// in place of a site they don't like. The internet works there, and only a
// real server can answer over HTTPS, so one that does settles it.
void SignInPage::confirm()
{
    QStringList args{QStringLiteral("--parallel"), QStringLiteral("--parallel-immediate"), QStringLiteral("--max-time"), QStringLiteral("5"),
                     QStringLiteral("--write-out"), QStringLiteral("%{http_code}\n")};
    for (const QString &address : NetShared::signInConfirm) {
        args << resolveTo(address) << QStringLiteral("--head") << QStringLiteral("--output") << QStringLiteral("/dev/null") << address;
    }
    QProcess *process = curl(args);
    connect(process, &QProcess::finished, this, [this, process] {
        bool real = false;
        for (const QByteArray &code : process->readAllStandardOutput().split('\n')) {
            real = real || code.trimmed().toInt() > 0;
        }
        process->deleteLater();
        m_asking = nullptr;
        settle(real ? Internet : SomebodyElse);
    });
}

void SignInPage::settle(Answer answer)
{
    if (answer == Internet) {
        encryptedDns();
        clear();
        return;
    }
    if (answer == SomebodyElse) {
        m_silent = 0;
        show();
        m_again.start(m_since.elapsed() < longAfter ? waiting : waitingLong);
        return;
    }
    if (m_silent < int(retries.size())) {
        m_again.start(retries[m_silent++]);
        return;
    }
    // Nobody answers any more, so there is no page to show either.
    clear();
}

void SignInPage::show()
{
    if (m_shown) {
        return;
    }
    // Browsers remember for good that the address sends them on to HTTPS,
    // where a sign-in page can't answer, so each time it is a new one.
    // NetworkManager asks there too, so it is an address and not a name.
    const QString address = QStringLiteral("http://%1/?sign-in=").arg(NetShared::signInServer) + QString::number(QRandomGenerator::global()->bounded(0x10000), 16);
    QDir().mkpath(checkFile.section(QLatin1Char('/'), 0, -2));
    QSaveFile file(checkFile);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "sign-in page:" << file.errorString();
        return;
    }
    file.write(QStringLiteral("# Written by wildos-network while this network has a sign-in page in\n"
                              "# the way, and removed once it has gone.\n"
                              "[connectivity]\nuri=%1\ninterval=60\n")
                   .arg(address)
                   .toUtf8());
    if (!file.commit()) {
        qWarning() << "sign-in page:" << file.errorString();
        return;
    }
    m_shown = true;
    qInfo() << "this network has a sign-in page";
    reloadManager();
}

void SignInPage::clear()
{
    if (!m_shown) {
        return;
    }
    m_shown = false;
    QFile::remove(checkFile);
    qInfo() << "the sign-in page is out of the way";
    reloadManager();
}

QString SignInPage::open()
{
    if (!m_shown) {
        return {};
    }
    plainDns();
    return NetShared::signInAddress + QStringLiteral("?sign-in=") + QString::number(QRandomGenerator::global()->bounded(0x10000), 16);
}

void SignInPage::plainDns()
{
    m_plainLongest.start();
    if (!m_plain.isEmpty()) {
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(NetShared::nmService, m_network, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    call << QStringLiteral("org.freedesktop.NetworkManager.Connection.Active") << QStringLiteral("Devices");
    const QDBusReply<QVariant> devices = QDBusConnection::systemBus().call(call, QDBus::Block, 3000);
    const auto paths = devices.isValid() ? NetShared::unpack<QList<QDBusObjectPath>>(devices.value()) : QList<QDBusObjectPath>();
    if (paths.isEmpty()) {
        return;
    }
    call = QDBusMessage::createMethodCall(NetShared::nmService, paths.constFirst().path(), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    call << QStringLiteral("org.freedesktop.NetworkManager.Device") << QStringLiteral("Interface");
    const QDBusReply<QVariant> name = QDBusConnection::systemBus().call(call, QDBus::Block, 3000);
    if (!name.isValid() || name.value().toString().isEmpty()) {
        return;
    }
    QDir().mkpath(plainFile.section(QLatin1Char('/'), 0, -2));
    QSaveFile file(plainFile);
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    file.write(name.value().toString().toUtf8());
    if (!file.commit()) {
        return;
    }
    m_plain = name.value().toString();
    // Only what is in use now: the saved network stays encrypted only.
    nmcli({QStringLiteral("device"), QStringLiteral("modify"), m_plain, QStringLiteral("connection.dns-over-tls"), QStringLiteral("no"),
           QStringLiteral("ipv4.dns"), QString(), QStringLiteral("ipv4.ignore-auto-dns"), QStringLiteral("no"),
           QStringLiteral("ipv6.dns"), QString(), QStringLiteral("ipv6.ignore-auto-dns"), QStringLiteral("no")});
    qInfo() << "signing in with the network's own DNS";
}

void SignInPage::encryptedDns()
{
    m_plainLongest.stop();
    if (m_plain.isEmpty()) {
        return;
    }
    nmcli({QStringLiteral("device"), QStringLiteral("reapply"), m_plain});
    m_plain.clear();
    QFile::remove(plainFile);
    qInfo() << "back to encrypted DNS";
    Q_EMIT dnsChanged();
}

void SignInPage::reloadManager()
{
    QDBusMessage call = QDBusMessage::createMethodCall(NetShared::nmService, managerPath, managerInterface, QStringLiteral("Reload"));
    // NM_MANAGER_RELOAD_FLAG_CONF: the settings only, no connection changes.
    call << 1u;
    QDBusConnection::systemBus().asyncCall(call);
}
