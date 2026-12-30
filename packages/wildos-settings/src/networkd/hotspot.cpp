#include "hotspot.h"
#include "netshared.h"

#include <PolkitQt1/Authority>
#include <PolkitQt1/Subject>

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>

#include <algorithm>
#include <utility>

namespace
{
const QString choicesFile = QStringLiteral("/etc/wildos/hotspot.json");
const QString runFile = QStringLiteral("/run/wildos/hotspot.json");
const QString managerPath = QStringLiteral("/org/freedesktop/NetworkManager");
const QString managerInterface = QStringLiteral("org.freedesktop.NetworkManager");
const QString deviceInterface = QStringLiteral("org.freedesktop.NetworkManager.Device");
const QString wirelessInterface = QStringLiteral("org.freedesktop.NetworkManager.Device.Wireless");
const QString activeInterface = QStringLiteral("org.freedesktop.NetworkManager.Connection.Active");
const QString shareAction = QStringLiteral("org.freedesktop.NetworkManager.wifi.share.protected");

// NMDeviceType
constexpr uint wifiType = 2;
constexpr uint tunType = 16;
constexpr uint wireguardType = 29;
// NMDeviceState
constexpr uint disconnected = 30;
constexpr uint deviceActivated = 100;
constexpr uint deactivating = 110;
// NMActiveConnectionState
constexpr uint activated = 2;
constexpr uint deactivated = 4;

constexpr int startLimitMs = 45000;
constexpr int interfaceLimitMs = 10000;
constexpr int pollMs = 10000;

QVariantMap properties(const QString &path, const QString &interface)
{
    if (path.isEmpty() || path == QLatin1String("/")) {
        return {};
    }
    QDBusMessage call = QDBusMessage::createMethodCall(NetShared::nmService, path, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                       QStringLiteral("GetAll"));
    call << interface;
    const QDBusReply<QVariantMap> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 3000);
    return reply.isValid() ? reply.value() : QVariantMap();
}

QString pathOf(const QVariantMap &map, const QString &key)
{
    const QString path = map.value(key).value<QDBusObjectPath>().path();
    return path == QLatin1String("/") ? QString() : path;
}

QStringList paths(const QVariantMap &map, const QString &key)
{
    QStringList list;
    for (const QDBusObjectPath &path : qdbus_cast<QList<QDBusObjectPath>>(map.value(key))) {
        list.append(path.path());
    }
    return list;
}

QDBusMessage managerCall(const QString &method)
{
    return QDBusMessage::createMethodCall(NetShared::nmService, managerPath, managerInterface, method);
}

QString output(const QString &program, const QStringList &args, bool *ok = nullptr)
{
    QProcess process;
    process.start(program, args);
    const bool success = process.waitForFinished(5000) && process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    if (!success) {
        qWarning().noquote() << program << args.join(QLatin1Char(' ')) << QString::fromUtf8(process.readAllStandardError()).trimmed();
    }
    if (ok) {
        *ok = success;
    }
    return QString::fromUtf8(process.readAllStandardOutput());
}

HotspotPlan::Radio radioOf(const QString &interface)
{
    static const QRegularExpression number(QStringLiteral("\\bwiphy (\\d+)"));
    const QRegularExpressionMatch m = number.match(output(QStringLiteral("iw"), {QStringLiteral("dev"), interface, QStringLiteral("info")}));
    if (!m.hasMatch()) {
        return {};
    }
    return HotspotPlan::parseRadio(output(QStringLiteral("iw"), {QStringLiteral("phy") + m.captured(1), QStringLiteral("info")}));
}

QString computerName()
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.hostname1"), QStringLiteral("/org/freedesktop/hostname1"),
                                                       QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
    call << QStringLiteral("org.freedesktop.hostname1");
    const QDBusReply<QVariantMap> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 3000);
    for (const QString &key : {QStringLiteral("PrettyHostname"), QStringLiteral("Hostname")}) {
        const QString name = HotspotPlan::fitName(reply.isValid() ? reply.value().value(key).toString() : QString());
        if (HotspotPlan::nameFits(name)) {
            return name;
        }
    }
    return QStringLiteral("Onyz OS");
}

QJsonObject readObject(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

bool writeObject(const QString &path, const QJsonObject &object)
{
    QDir().mkpath(path.section(QLatin1Char('/'), 0, -2));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    // Before a word of it is written.
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    file.write(QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n');
    return file.commit();
}
}

Hotspot::Hotspot(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<NetShared::Profile>();

    m_soon.setSingleShot(true);
    m_soon.setInterval(700);
    connect(&m_soon, &QTimer::timeout, this, [this] {
        if (m_asked) {
            look();
        }
    });
    m_poll.setInterval(pollMs);
    connect(&m_poll, &QTimer::timeout, this, &Hotspot::count);
    m_limit.setSingleShot(true);
    connect(&m_limit, &QTimer::timeout, this, [this] {
        m_state == QLatin1String("stopping") ? ended() : end(QStringLiteral("failed"));
    });
    m_waiting.setInterval(250);
    connect(&m_waiting, &QTimer::timeout, this, &Hotspot::waitForInterface);
    m_radio.setInterval(250);
    connect(&m_radio, &QTimer::timeout, this, &Hotspot::waitForRadio);

    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(NetShared::nmService, managerPath, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"), &m_soon, SLOT(start()));
    bus.connect(NetShared::nmService, QString(), deviceInterface, QStringLiteral("StateChanged"), &m_soon, SLOT(start()));
    bus.registerObject(QStringLiteral("/org/wildos/Hotspot"), this, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals);

    if (QFile::exists(runFile)) {
        adopt();
    }
}

// This service was updated or restarted while the hotspot was on.
void Hotspot::adopt()
{
    const QJsonObject run = readObject(runFile);
    m_interface = run.value(QStringLiteral("interface")).toString();
    m_backConnection = run.value(QStringLiteral("backConnection")).toString();
    m_backDevice = run.value(QStringLiteral("backDevice")).toString();
    m_forward = run.value(QStringLiteral("forward")).toString();
    m_used.beside = m_interface == NetShared::hotspotInterface;
    m_used.band = run.value(QStringLiteral("band")).toString();
    m_used.follows = run.value(QStringLiteral("follows")).toBool();
    m_usedSource = run.value(QStringLiteral("source")).toString();
    for (const QString &path : paths(properties(managerPath, managerInterface), QStringLiteral("ActiveConnections"))) {
        if (properties(path, activeInterface).value(QStringLiteral("Uuid")).toString() == NetShared::hotspotUuid) {
            m_state = QStringLiteral("starting");
            m_limit.start(startLimitMs);
            // Once whoever listens to aboutToShare has been connected.
            QTimer::singleShot(0, this, [this, path] {
                Q_EMIT aboutToShare(m_interface);
                watchActive(path);
            });
            return;
        }
    }
    ended();
}

bool Hotspot::allowed()
{
    if (!calledFromDBus()) {
        return true;
    }
    using namespace PolkitQt1;
    const Authority::Result result = Authority::instance()->checkAuthorizationSync(shareAction, SystemBusNameSubject(message().service()), Authority::None);
    if (result != Authority::Yes) {
        sendErrorReply(QDBusError::AccessDenied, QStringLiteral("not allowed to share this connection"));
        return false;
    }
    return true;
}

void Hotspot::refuse(const QString &reason)
{
    if (calledFromDBus()) {
        sendErrorReply(QStringLiteral("org.wildos.Hotspot.Refused"), reason);
    }
}

Hotspot::Choices Hotspot::choices()
{
    const QJsonObject saved = readObject(choicesFile);
    Choices c;
    c.name = saved.value(QStringLiteral("name")).toString();
    if (!HotspotPlan::nameFits(c.name)) {
        if (m_computer.isEmpty()) {
            m_computer = computerName();
        }
        c.name = m_computer;
    }
    c.password = saved.value(QStringLiteral("password")).toString();
    const QString band = saved.value(QStringLiteral("band")).toString();
    if (band == QLatin1String("bg") || band == QLatin1String("a")) {
        c.band = band;
    }
    c.idle = std::clamp(saved.value(QStringLiteral("idle")).toInt(c.idle), 0, 240);
    if (!HotspotPlan::passwordFits(c.password)) {
        c.password = HotspotPlan::newPassword();
        save(c);
    }
    return c;
}

void Hotspot::save(const Choices &c)
{
    writeObject(choicesFile, QJsonObject{{QStringLiteral("name"), c.name},
                                         {QStringLiteral("password"), c.password},
                                         {QStringLiteral("band"), c.band},
                                         {QStringLiteral("idle"), c.idle}});
}

QString Hotspot::Status()
{
    m_asked = true;
    m_soon.stop();
    look();
    return m_told;
}

QString Hotspot::Password()
{
    return allowed() ? choices().password : QString();
}

void Hotspot::Configure(const QVariantMap &changes)
{
    if (!allowed()) {
        return;
    }
    const Choices before = choices();
    Choices c = before;
    if (changes.contains(QStringLiteral("name"))) {
        c.name = changes.value(QStringLiteral("name")).toString().trimmed();
    }
    if (changes.contains(QStringLiteral("password"))) {
        c.password = changes.value(QStringLiteral("password")).toString();
    }
    if (changes.contains(QStringLiteral("band"))) {
        c.band = changes.value(QStringLiteral("band")).toString();
    }
    if (changes.contains(QStringLiteral("idle"))) {
        c.idle = changes.value(QStringLiteral("idle")).toInt();
    }
    if (!HotspotPlan::nameFits(c.name) || !HotspotPlan::passwordFits(c.password) || c.idle < 0 || c.idle > 240
        || !QStringList{QStringLiteral("auto"), QStringLiteral("bg"), QStringLiteral("a")}.contains(c.band)) {
        refuse(QStringLiteral("not-valid"));
        return;
    }
    save(c);
    if (c.idle != before.idle) {
        m_empty.restart();
    }
    // Whoever is connected has to join again with the new details.
    if ((m_state == QLatin1String("on") || m_state == QLatin1String("starting"))
        && (c.name != before.name || c.password != before.password || c.band != before.band)) {
        m_restart = true;
        end(QString());
    }
    look();
}

void Hotspot::Start(bool leave)
{
    if (!allowed() || m_state == QLatin1String("on") || m_state == QLatin1String("starting")) {
        return;
    }
    if (m_state == QLatin1String("stopping")) {
        m_leave = leave;
        m_restart = true;
        return;
    }
    m_asked = true;
    look();
    if (m_turnsOn) {
        QDBusMessage call = QDBusMessage::createMethodCall(NetShared::nmService, managerPath, QStringLiteral("org.freedesktop.DBus.Properties"),
                                                           QStringLiteral("Set"));
        call << managerInterface << QStringLiteral("WirelessEnabled") << QVariant::fromValue(QDBusVariant(true));
        QDBusConnection::systemBus().asyncCall(call);
        m_ended.clear();
        m_used = {};
        m_usedSource = m_source;
        setState(QStringLiteral("starting"));
        m_limit.start(interfaceLimitMs);
        m_radio.start();
        return;
    }
    if (!m_plan.reason.isEmpty()) {
        refuse(m_plan.reason);
        return;
    }
    if (!m_plan.leaves.isEmpty() && !leave) {
        refuse(QStringLiteral("leaves"));
        return;
    }
    begin(leave);
}

void Hotspot::Stop()
{
    if (!allowed()) {
        return;
    }
    m_restart = false;
    if (m_state == QLatin1String("on") || m_state == QLatin1String("starting")) {
        end(QString());
    }
}

QList<HotspotPlan::Card> Hotspot::readCards(bool *wifiOn, bool *otherUplink, QString *source)
{
    const QVariantMap manager = properties(managerPath, managerInterface);
    m_hardwareOn = manager.value(QStringLiteral("WirelessHardwareEnabled"), true).toBool();
    *wifiOn = manager.value(QStringLiteral("WirelessEnabled")).toBool() && m_hardwareOn;
    *otherUplink = false;
    QList<HotspotPlan::Card> cards;
    QString wifiSource;
    for (const QString &path : paths(manager, QStringLiteral("Devices"))) {
        const QVariantMap device = properties(path, deviceInterface);
        const QString interface = device.value(QStringLiteral("Interface")).toString();
        const uint type = device.value(QStringLiteral("DeviceType")).toUInt();
        const uint state = device.value(QStringLiteral("State")).toUInt();
        // A VPN's tunnel runs over one of the others.
        if (interface == NetShared::hotspotInterface || interface == m_interface || type == tunType || type == wireguardType) {
            continue;
        }
        const QVariantMap active = properties(pathOf(device, QStringLiteral("ActiveConnection")), activeInterface);
        const bool uplink = state == deviceActivated
            && !properties(pathOf(device, QStringLiteral("Ip4Config")), QStringLiteral("org.freedesktop.NetworkManager.IP4Config"))
                    .value(QStringLiteral("Gateway")).toString().isEmpty();
        const QString name = active.value(QStringLiteral("Id")).toString();
        if (type != wifiType) {
            if (uplink && !*otherUplink) {
                *otherUplink = true;
                *source = name;
            }
            continue;
        }
        if (!device.value(QStringLiteral("Managed")).toBool()) {
            continue;
        }
        HotspotPlan::Card card;
        card.interface = interface;
        card.path = path;
        card.radio = radioOf(interface);
        card.ready = state >= disconnected;
        card.inUse = state > disconnected && state < deactivating;
        card.network = name;
        card.connection = pathOf(active, QStringLiteral("Connection"));
        card.uplink = uplink;
        const QString ap = pathOf(properties(path, wirelessInterface), QStringLiteral("ActiveAccessPoint"));
        card.frequency = properties(ap, QStringLiteral("org.freedesktop.NetworkManager.AccessPoint")).value(QStringLiteral("Frequency")).toInt();
        if (uplink && wifiSource.isEmpty()) {
            wifiSource = name;
        }
        cards.append(card);
    }
    if (!*otherUplink) {
        *source = wifiSource;
    }
    return cards;
}

void Hotspot::look()
{
    const Choices c = choices();
    const bool idle = m_state == QLatin1String("off");
    if (idle) {
        bool wifiOn = false;
        bool otherUplink = false;
        QString source;
        const QList<HotspotPlan::Card> cards = readCards(&wifiOn, &otherUplink, &source);
        m_available = std::any_of(cards.cbegin(), cards.cend(), [](const HotspotPlan::Card &card) { return card.radio.ap; });
        m_plan = HotspotPlan::make(cards, wifiOn, otherUplink, c.band);
        m_turnsOn = m_plan.reason == QLatin1String("wifi-off") && m_hardwareOn && otherUplink;
        m_source = source;
        m_bands = m_plan.card >= 0 ? HotspotPlan::bands(cards.at(m_plan.card).radio) : QStringList();
    } else {
        m_available = true;
    }
    const HotspotPlan::Plan &plan = idle ? m_plan : m_used;
    const QJsonObject status{{QStringLiteral("state"), m_state},
                             {QStringLiteral("available"), m_available},
                             {QStringLiteral("reason"), idle && !m_turnsOn ? plan.reason : QString()},
                             {QStringLiteral("beside"), plan.beside},
                             {QStringLiteral("leaves"), idle ? plan.leaves : QString()},
                             {QStringLiteral("follows"), plan.follows},
                             {QStringLiteral("name"), c.name},
                             {QStringLiteral("band"), c.band},
                             {QStringLiteral("bands"), QJsonArray::fromStringList(m_bands)},
                             {QStringLiteral("usedBand"), plan.band},
                             {QStringLiteral("idle"), c.idle},
                             {QStringLiteral("clients"), m_state == QLatin1String("on") ? m_clients : -1},
                             {QStringLiteral("source"), idle ? m_source : m_usedSource},
                             {QStringLiteral("ended"), idle ? m_ended : QString()}};
    const QString text = QString::fromUtf8(QJsonDocument(status).toJson(QJsonDocument::Compact));
    if (text != m_told) {
        m_told = text;
        Q_EMIT Changed(text);
    }
}

void Hotspot::setState(const QString &state)
{
    m_state = state;
    if (m_asked) {
        look();
    }
}

void Hotspot::note()
{
    writeObject(runFile, QJsonObject{{QStringLiteral("interface"), m_interface},
                                     {QStringLiteral("backConnection"), m_backConnection},
                                     {QStringLiteral("backDevice"), m_backDevice},
                                     {QStringLiteral("forward"), m_forward},
                                     {QStringLiteral("band"), m_used.band},
                                     {QStringLiteral("follows"), m_used.follows},
                                     {QStringLiteral("source"), m_usedSource}});
}

void Hotspot::begin(bool leave)
{
    bool wifiOn = false;
    bool otherUplink = false;
    const Choices c = choices();
    const QList<HotspotPlan::Card> cards = readCards(&wifiOn, &otherUplink, &m_usedSource);
    m_used = HotspotPlan::make(cards, wifiOn, otherUplink, c.band);
    // Things can have changed since the button was drawn.
    if (!m_used.reason.isEmpty() || (!m_used.leaves.isEmpty() && !leave)) {
        m_ended = QStringLiteral("failed");
        rejoin();
        setState(QStringLiteral("off"));
        return;
    }
    const HotspotPlan::Card card = cards.at(m_used.card);
    m_bands = HotspotPlan::bands(card.radio);
    m_leave = leave;
    m_ended.clear();
    m_clients = -1;
    m_active.clear();
    // Kept from before when it is only starting again with new details.
    if (!m_used.leaves.isEmpty()) {
        m_backConnection = card.connection;
        m_backDevice = card.path;
    }
    m_interface = m_used.beside ? NetShared::hotspotInterface : card.interface;
    m_forward = output(QStringLiteral("sysctl"), {QStringLiteral("-n"), QStringLiteral("net.ipv4.ip_forward")}).trimmed();
    note();
    setState(QStringLiteral("starting"));
    m_limit.start(startLimitMs);
    Q_EMIT aboutToShare(m_interface);

    if (!m_used.beside) {
        activate(card.path);
        return;
    }
    if (QFile::exists(QStringLiteral("/sys/class/net/") + m_interface)) {
        output(QStringLiteral("iw"), {QStringLiteral("dev"), m_interface, QStringLiteral("del")});
    }
    bool ok = false;
    output(QStringLiteral("iw"), {QStringLiteral("dev"), card.interface, QStringLiteral("interface"), QStringLiteral("add"), m_interface,
                                  QStringLiteral("type"), QStringLiteral("__ap")}, &ok);
    if (!ok) {
        end(QStringLiteral("failed"));
        return;
    }
    m_limit.start(interfaceLimitMs);
    m_waiting.start();
}

// Wi-Fi was off a moment ago: the card needs a second or two, and only then
// says which channels it may use here. A network it joins by itself meanwhile
// is one the person had left, so the hotspot may take the card from it.
void Hotspot::waitForRadio()
{
    bool wifiOn = false;
    bool otherUplink = false;
    QString source;
    const QList<HotspotPlan::Card> cards = readCards(&wifiOn, &otherUplink, &source);
    const HotspotPlan::Plan plan = HotspotPlan::make(cards, wifiOn, otherUplink, choices().band);
    if (!plan.reason.isEmpty() || !cards.at(plan.card).ready) {
        return;
    }
    m_radio.stop();
    m_limit.stop();
    begin(true);
}

// NetworkManager takes a moment to notice the new interface and get
// wpa_supplicant ready on it.
void Hotspot::waitForInterface()
{
    QDBusMessage call = managerCall(QStringLiteral("GetDeviceByIpIface"));
    call << m_interface;
    const QDBusReply<QDBusObjectPath> reply = QDBusConnection::systemBus().call(call, QDBus::Block, 3000);
    if (!reply.isValid() || properties(reply.value().path(), deviceInterface).value(QStringLiteral("State")).toUInt() < disconnected) {
        return;
    }
    m_waiting.stop();
    m_limit.start(startLimitMs);
    activate(reply.value().path());
}

void Hotspot::activate(const QString &devicePath)
{
    const Choices c = choices();
    QVariantMap wireless{{QStringLiteral("ssid"), c.name.toUtf8()},
                         {QStringLiteral("mode"), QStringLiteral("ap")},
                         {QStringLiteral("band"), m_used.band},
                         // One made-up address for the hotspot, so devices
                         // that joined before know it again and the card's
                         // own is not broadcast.
                         {QStringLiteral("assigned-mac-address"), QStringLiteral("stable")}};
    if (m_used.channel > 0) {
        wireless.insert(QStringLiteral("channel"), uint(m_used.channel));
    }
    const NetShared::Profile profile{
        {QStringLiteral("connection"),
         {{QStringLiteral("id"), QStringLiteral("Mobile hotspot")},
          {QStringLiteral("uuid"), NetShared::hotspotUuid},
          {QStringLiteral("type"), QStringLiteral("802-11-wireless")},
          {QStringLiteral("interface-name"), m_interface},
          {QStringLiteral("autoconnect"), false}}},
        {QStringLiteral("802-11-wireless"), wireless},
        {QStringLiteral("802-11-wireless-security"),
         {{QStringLiteral("key-mgmt"), QStringLiteral("wpa-psk")},
          {QStringLiteral("psk"), c.password},
          // WPA2 with AES only, never the older WPA beside it.
          {QStringLiteral("proto"), QStringList{QStringLiteral("rsn")}},
          {QStringLiteral("pairwise"), QStringList{QStringLiteral("ccmp")}},
          {QStringLiteral("group"), QStringList{QStringLiteral("ccmp")}}}},
        {QStringLiteral("ipv4"), {{QStringLiteral("method"), QStringLiteral("shared")}}},
        // Shared IPv6 needs a range from the provider that few give, and a
        // device with only half of it waits on every page.
        {QStringLiteral("ipv6"), {{QStringLiteral("method"), QStringLiteral("disabled")}}}};

    QDBusMessage call = managerCall(QStringLiteral("AddAndActivateConnection2"));
    call << QVariant::fromValue(profile) << QVariant::fromValue(QDBusObjectPath(devicePath)) << QVariant::fromValue(QDBusObjectPath(QStringLiteral("/")))
         << QVariantMap{{QStringLiteral("persist"), QStringLiteral("volatile")}};
    m_asking = true;
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 30000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        m_asking = false;
        const QDBusPendingReply<QDBusObjectPath, QDBusObjectPath, QVariantMap> reply = *w;
        if (reply.isError()) {
            qWarning().noquote() << "hotspot:" << reply.error().message();
            if (m_state == QLatin1String("starting")) {
                m_ended = QStringLiteral("failed");
            }
            ended();
            return;
        }
        watchActive(reply.argumentAt<1>().path());
        // Turned off again before NetworkManager had answered.
        if (m_state == QLatin1String("stopping")) {
            end(m_ended);
        }
    });
}

void Hotspot::watchActive(const QString &path)
{
    m_active = path;
    QDBusConnection::systemBus().connect(NetShared::nmService, path, activeInterface, QStringLiteral("StateChanged"), this, SLOT(activeStateChanged(uint, uint)));
    // It may have got there before anyone was listening.
    const uint state = properties(path, activeInterface).value(QStringLiteral("State"), deactivated).toUInt();
    if (state == activated || state == deactivated) {
        activeStateChanged(state, 0);
    }
}

void Hotspot::activeStateChanged(uint state, uint reason)
{
    if (state == activated && m_state == QLatin1String("starting")) {
        m_limit.stop();
        m_empty.start();
        m_clients = 0;
        m_poll.start();
        setState(QStringLiteral("on"));
    } else if (state == deactivated && !m_active.isEmpty()) {
        if (m_state == QLatin1String("starting")) {
            qWarning() << "hotspot: NetworkManager could not start it, reason" << reason;
            m_ended = QStringLiteral("failed");
        } else if (m_state == QLatin1String("on")) {
            // Flight mode, sleep, or somebody using the card for a network.
            m_ended = QStringLiteral("stopped");
        }
        ended();
    }
}

void Hotspot::count()
{
    bool ok = false;
    const QString stations = output(QStringLiteral("iw"), {QStringLiteral("dev"), m_interface, QStringLiteral("station"), QStringLiteral("dump")}, &ok);
    m_clients = ok ? HotspotPlan::stationCount(stations) : -1;
    const int idle = choices().idle;
    if (m_clients != 0) {
        m_empty.restart();
    } else if (idle > 0 && m_empty.hasExpired(qint64(idle) * 60000)) {
        end(QStringLiteral("idle"));
        return;
    }
    if (m_asked) {
        look();
    }
}

void Hotspot::end(const QString &why)
{
    m_poll.stop();
    m_waiting.stop();
    m_radio.stop();
    m_limit.stop();
    m_ended = why;
    setState(QStringLiteral("stopping"));
    m_limit.start(startLimitMs);
    if (m_asking) {
        // activate() carries on once NetworkManager has answered.
        return;
    }
    if (m_active.isEmpty()) {
        ended();
        return;
    }
    QDBusMessage call = managerCall(QStringLiteral("DeactivateConnection"));
    call << QVariant::fromValue(QDBusObjectPath(m_active));
    auto watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 15000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError() && m_state == QLatin1String("stopping")) {
            ended();
        }
    });
}

// It is down, whoever did it: everything it needed goes too.
void Hotspot::ended()
{
    m_poll.stop();
    m_waiting.stop();
    m_radio.stop();
    m_limit.stop();
    if (!m_active.isEmpty()) {
        QDBusConnection::systemBus().disconnect(NetShared::nmService, m_active, activeInterface, QStringLiteral("StateChanged"), this,
                                                SLOT(activeStateChanged(uint, uint)));
        m_active.clear();
    }
    if (m_interface == NetShared::hotspotInterface && (m_used.beside || QFile::exists(QStringLiteral("/sys/class/net/") + m_interface))) {
        output(QStringLiteral("iw"), {QStringLiteral("dev"), m_interface, QStringLiteral("del")});
    }
    restoreForwarding();
    if (!m_restart) {
        rejoin();
    }
    m_interface.clear();
    m_clients = -1;
    QFile::remove(runFile);
    Q_EMIT aboutToShare(QString());
    setState(QStringLiteral("off"));
    if (std::exchange(m_restart, false)) {
        begin(m_leave);
    }
}

// Back to the network the card had to leave.
void Hotspot::rejoin()
{
    if (m_backConnection.isEmpty()) {
        return;
    }
    QDBusMessage call = managerCall(QStringLiteral("ActivateConnection"));
    call << QVariant::fromValue(QDBusObjectPath(m_backConnection)) << QVariant::fromValue(QDBusObjectPath(m_backDevice))
         << QVariant::fromValue(QDBusObjectPath(QStringLiteral("/")));
    QDBusConnection::systemBus().asyncCall(call);
    m_backConnection.clear();
    m_backDevice.clear();
}

// NetworkManager turns on passing traffic between networks for a hotspot and
// leaves it on. It goes back to how it was, unless something else that needs
// it (a container, Windows mode, another shared connection) came along.
void Hotspot::restoreForwarding()
{
    if (std::exchange(m_forward, QString()) != QLatin1String("0")) {
        return;
    }
    static const QStringList others{QStringLiteral("virbr*"), QStringLiteral("wildos-win*"), QStringLiteral("docker*"), QStringLiteral("br-*"),
                                    QStringLiteral("podman*"), QStringLiteral("lxc*"), QStringLiteral("lxd*"), QStringLiteral("incus*"),
                                    QStringLiteral("waydroid*"), QStringLiteral("veth*"), QStringLiteral("ve-*"), QStringLiteral("vb-*")};
    if (!QDir(QStringLiteral("/sys/class/net")).entryList(others, QDir::Dirs | QDir::System).isEmpty()) {
        return;
    }
    for (const QString &path : paths(properties(managerPath, managerInterface), QStringLiteral("ActiveConnections"))) {
        const QVariantMap active = properties(path, activeInterface);
        if (active.value(QStringLiteral("Uuid")).toString() != NetShared::hotspotUuid
            && NetShared::sharesInternet(NetShared::profile(pathOf(active, QStringLiteral("Connection"))))) {
            return;
        }
    }
    output(QStringLiteral("sysctl"), {QStringLiteral("-q"), QStringLiteral("-w"), QStringLiteral("net.ipv4.ip_forward=0")});
}
