#include "dnsroad.h"
#include "netshared.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QFile>
#include <QProcess>
#include <QSslSocket>

#include <array>

namespace
{
const QString managerPath = QStringLiteral("/org/freedesktop/NetworkManager");
const QString managerInterface = QStringLiteral("org.freedesktop.NetworkManager");
// Where wildos-dns listens (wildos-dns@.service).
const QString here = QStringLiteral("127.0.0.55");
constexpr int directTimeout = 4000;
// A network can take a moment to start passing anything on, and the
// internet can be away for hours.
constexpr std::array retries{2000, 4000, 8000, 15000, 30000};
constexpr int later = 60000;
// How often a network on the web's port gets another go at the real one.
constexpr int backAfter = 10 * 60 * 1000;

QVariant nmValue(const QString &path, const QString &interface, const QString &name)
{
    QDBusMessage call = QDBusMessage::createMethodCall(NetShared::nmService, path, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    call << interface << name;
    const QDBusReply<QVariant> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 3000);
    return reply.isValid() ? reply.value() : QVariant();
}

QString run(const QString &program, const QStringList &args)
{
    QProcess process;
    process.start(program, args);
    if (!process.waitForFinished(10000)) {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    return process.exitCode() == 0 ? QString::fromUtf8(process.readAllStandardOutput()) : QString();
}

QString unit(const QString &provider)
{
    return QStringLiteral("wildos-dns@%1.service").arg(provider);
}
}

DnsRoad::DnsRoad(QObject *parent)
    : QObject(parent)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(500);
    connect(&m_soon, &QTimer::timeout, this, &DnsRoad::look);
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &DnsRoad::tryDirect);
    QDBusConnection::systemBus().connect(NetShared::nmService, managerPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                                         QStringLiteral("PropertiesChanged"), this, SLOT(managerChanged(QString, QVariantMap, QStringList)));
    m_soon.start();
}

void DnsRoad::managerChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    if (interface == managerInterface && changed.contains(QStringLiteral("PrimaryConnection"))) {
        m_soon.start();
    }
}

void DnsRoad::look()
{
    ++m_round;
    m_again.stop();
    giveBack();
    m_tries = 0;
    m_provider.clear();
    const QString active = nmValue(managerPath, managerInterface, QStringLiteral("PrimaryConnection")).value<QDBusObjectPath>().path();
    if (active.size() < 2) {
        return;
    }
    const QString activeInterface = managerInterface + QStringLiteral(".Connection.Active");
    const auto devices = NetShared::unpack<QList<QDBusObjectPath>>(nmValue(active, activeInterface, QStringLiteral("Devices")));
    const QString path = nmValue(active, activeInterface, QStringLiteral("Connection")).value<QDBusObjectPath>().path();
    const NetShared::Profile p = NetShared::profile(path);
    if (devices.isEmpty() || p.isEmpty()) {
        return;
    }
    // Only for a provider's servers. Those somebody typed in are asked the
    // way they were typed in.
    const QString choice = NetShared::dnsChoice(NetShared::profileDnsAddresses(p),
                                                p.value(QStringLiteral("ipv4")).value(QStringLiteral("ignore-auto-dns")).toBool());
    const NetShared::DnsProvider *provider = NetShared::provider(choice);
    if (!provider) {
        return;
    }
    m_network = active;
    m_device = nmValue(devices.constFirst().path(), managerInterface + QStringLiteral(".Device"), QStringLiteral("Interface")).toString();
    m_provider = choice;
    const QString first = QString::fromLatin1(provider->ipv4).section(QLatin1Char(','), 0, 0);
    m_server = NetShared::serverAddress(first);
    m_serverName = first.section(QLatin1Char('#'), 1);
    tryDirect();
}

void DnsRoad::tryDirect()
{
    if (m_provider.isEmpty() || m_device.isEmpty()) {
        return;
    }
    const int round = m_round;
    // As far as a checked certificate: some networks pick up on this port and
    // then break the encryption, and nothing would ever be looked up.
    auto socket = new QSslSocket(this);
    auto done = [this, socket, round](bool ok) {
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        if (round != m_round) {
            return;
        }
        if (ok) {
            giveBack();
        } else if (m_web) {
            m_again.start(backAfter);
        } else {
            tryWeb();
        }
    };
    connect(socket, &QSslSocket::encrypted, this, [done] { done(true); });
    connect(socket, &QSslSocket::errorOccurred, this, [done] { done(false); });
    QTimer::singleShot(directTimeout, socket, [done] { done(false); });
    socket->connectToHostEncrypted(m_server, 853, m_serverName);
}

// Asks for a name every resolver knows, over HTTPS with the certificate
// checked, so a sign-in page or a filter in between doesn't count.
void DnsRoad::tryWeb()
{
    const int round = m_round;
    auto process = new QProcess(this);
    process->setStandardErrorFile(QProcess::nullDevice());
    connect(process, &QProcess::finished, this, [this, process, round](int code) {
        process->deleteLater();
        if (round != m_round) {
            return;
        }
        if (code == 0) {
            takeWeb();
            m_again.start(backAfter);
            return;
        }
        m_again.start(m_tries < int(retries.size()) ? retries[m_tries] : later);
        ++m_tries;
    });
    // The root servers' names, as RFC 8484 writes a question in an address.
    process->start(QStringLiteral("curl"),
                   {QStringLiteral("-q"), QStringLiteral("--silent"), QStringLiteral("--fail"), QStringLiteral("--noproxy"), QStringLiteral("*"),
                    QStringLiteral("--max-time"), QStringLiteral("8"), QStringLiteral("--output"), QStringLiteral("/dev/null"), QStringLiteral("--header"),
                    QStringLiteral("Accept: application/dns-message"),
                    QStringLiteral("https://%1/dns-query?dns=AAABAAABAAAAAAAAAAACAAE").arg(m_server)});
}

void DnsRoad::takeWeb()
{
    run(QStringLiteral("systemctl"), {QStringLiteral("start"), unit(m_provider)});
    run(QStringLiteral("resolvectl"), {QStringLiteral("dns"), m_device, here});
    run(QStringLiteral("resolvectl"), {QStringLiteral("dnsovertls"), m_device, QStringLiteral("no")});
    if (!m_web) {
        qInfo("This network blocks encrypted DNS on its own port, so it goes over HTTPS");
    }
    m_web = true;
}

void DnsRoad::giveBack()
{
    if (!m_web) {
        return;
    }
    m_web = false;
    run(QStringLiteral("nmcli"), {QStringLiteral("device"), QStringLiteral("reapply"), m_device});
    run(QStringLiteral("systemctl"), {QStringLiteral("stop"), unit(m_provider)});
    qInfo("Encrypted DNS is back on its own port");
}
