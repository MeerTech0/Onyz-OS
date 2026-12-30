#include "diskpassword.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <fcntl.h>
#include <shadow.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
const QString stateDir = QStringLiteral("/var/lib/wildos/disk-password");
const QString journalPath = stateDir + QStringLiteral("/journal.json");
const char lockPath[] = "/run/wildos-disk-password.lock";
constexpr int slotCount = 32;

#ifdef WILDOS_TEST
const QString crypttab = qEnvironmentVariable("CRYPTTAB");

// Stands in for a power cut at a named point.
void reached(const char *point)
{
    if (qgetenv("STOP") == point) {
        ::_exit(99);
    }
}
#else
const QString crypttab = QStringLiteral("/etc/crypttab");

void reached(const char *)
{
}
#endif

struct Run {
    int code = -1;
    QByteArray out;
    QByteArray error;
};

Run cryptsetup(const QStringList &arguments, const QByteArray &input = {})
{
    QProcess process;
    QProcessEnvironment env;
    env.insert(QStringLiteral("PATH"), QStringLiteral("/usr/sbin:/usr/bin:/sbin:/bin"));
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    process.setProcessEnvironment(env);
    process.start(QStringLiteral("cryptsetup"), arguments);
    if (!process.waitForStarted(5000)) {
        return {};
    }
    process.write(input);
    process.closeWriteChannel();
    if (!process.waitForFinished(120 * 1000) || process.exitStatus() != QProcess::NormalExit) {
        process.kill();
        process.waitForFinished(5000);
        return {};
    }
    return {process.exitCode(), process.readAllStandardOutput(), process.readAllStandardError().trimmed()};
}

class Lock
{
public:
    explicit Lock(bool wait)
        : m_fd(::open(lockPath, O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600))
        , m_held(m_fd >= 0 && ::flock(m_fd, LOCK_EX | (wait ? 0 : LOCK_NB)) == 0)
    {
    }
    ~Lock()
    {
        if (m_fd >= 0) {
            ::close(m_fd);
        }
    }
    Q_DISABLE_COPY_MOVE(Lock)
    bool held() const
    {
        return m_held;
    }

private:
    int m_fd;
    bool m_held;
};

// The encrypted partitions a person types a password for at start-up. More
// than one opens with the same password when the disks were set up by hand,
// and one left behind would ask for the old password.
QStringList devices()
{
    QStringList found;
    QFile file(crypttab);
    if (!file.open(QIODevice::ReadOnly)) {
        return found;
    }
    const auto lines = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QStringList fields = raw.simplified().split(QLatin1Char(' '));
        if (fields.size() < 2 || fields.at(0).startsWith(QLatin1Char('#'))) {
            continue;
        }
        const QString key = fields.value(2);
        if (!key.isEmpty() && key != QLatin1String("none") && key != QLatin1String("-")) {
            continue;
        }
        QString source = fields.at(1);
        if (source.startsWith(QLatin1String("UUID="))) {
            source = QStringLiteral("/dev/disk/by-uuid/") + source.mid(5).remove(QLatin1Char('"'));
        }
        if (QFile::exists(source) && !found.contains(source)) {
            found << source;
        }
    }
    return found;
}

struct Header {
    bool read = false;
    // Slot number to its salt, which tells a slot from a later one with the
    // same number.
    QMap<int, QString> salts;
    QSet<int> withToken;
};

Header header(const QString &device)
{
    const Run dump = cryptsetup({QStringLiteral("luksDump"), QStringLiteral("--dump-json-metadata"), device});
    const QJsonObject meta = QJsonDocument::fromJson(dump.out).object();
    Header result;
    if (dump.code != 0 || !meta.contains(QLatin1String("keyslots"))) {
        return result;
    }
    result.read = true;
    const QJsonObject keyslots = meta.value(QLatin1String("keyslots")).toObject();
    for (auto it = keyslots.begin(); it != keyslots.end(); ++it) {
        result.salts.insert(it.key().toInt(), it->toObject().value(QLatin1String("kdf")).toObject().value(QLatin1String("salt")).toString());
    }
    const QJsonObject tokens = meta.value(QLatin1String("tokens")).toObject();
    for (const auto &token : tokens) {
        const QJsonArray slots_ = token.toObject().value(QLatin1String("keyslots")).toArray();
        for (const auto &slot : slots_) {
            result.withToken.insert(slot.toString().toInt());
        }
    }
    return result;
}

bool opens(const QString &device, const QByteArray &password, int slot)
{
    return cryptsetup({QStringLiteral("open"), QStringLiteral("--test-passphrase"), QStringLiteral("--batch-mode"),
                       QStringLiteral("--key-slot=%1").arg(slot), QStringLiteral("--key-file=-"), device},
                      password)
               .code
        == 0;
}

// The slot the password opens, or -1. The recovery key opens one too until
// it has been checked and tagged, so anything shaped like it never counts.
int passwordSlot(const QString &device, const Header &known, const QByteArray &password)
{
    static const QRegularExpression recoveryKey(QStringLiteral("^([A-Z0-9]{5}-){5}[A-Z0-9]{5}$"));
    if (password.isEmpty() || recoveryKey.match(QString::fromUtf8(password).trimmed().toUpper()).hasMatch()) {
        return -1;
    }
    for (auto it = known.salts.begin(); it != known.salts.end(); ++it) {
        if (!known.withToken.contains(it.key()) && opens(device, password, it.key())) {
            return it.key();
        }
    }
    return -1;
}

// Both passwords go in through memory only: the current one on standard
// input, the new one as a file that exists in this process alone.
bool addKey(const QString &device, const QByteArray &current, const QByteArray &next, int slot)
{
    const int fd = ::memfd_create("wildos-disk-password", 0);
    if (fd < 0) {
        return false;
    }
    const bool written = ::write(fd, next.constData(), size_t(next.size())) == next.size();
    const Run added = written ? cryptsetup({QStringLiteral("luksAddKey"), QStringLiteral("--batch-mode"), QStringLiteral("--key-slot=%1").arg(slot),
                                            QStringLiteral("--key-file=-"), device, QStringLiteral("/proc/self/fd/%1").arg(fd)},
                                           current)
                              : Run();
    ::close(fd);
    if (added.code != 0) {
        qWarning("the disk did not take the new password: %s", added.error.constData());
    }
    return added.code == 0;
}

bool killSlot(const QString &device, int slot)
{
    const Run removed = cryptsetup({QStringLiteral("luksKillSlot"), QStringLiteral("--batch-mode"), device, QString::number(slot)});
    if (removed.code != 0) {
        qWarning("could not remove key slot %d: %s", slot, removed.error.constData());
    }
    return removed.code == 0;
}

bool syncDir()
{
    const int fd = ::open(QFile::encodeName(stateDir).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    const bool done = fd >= 0 && ::fsync(fd) == 0;
    if (fd >= 0) {
        ::close(fd);
    }
    return done;
}

// On the disk before the step it describes is taken.
bool writeJournal(const QJsonObject &entry)
{
    ::mkdir(QFile::encodeName(stateDir).constData(), 0700);
    QSaveFile file(journalPath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(QJsonDocument(entry).toJson());
    return file.commit() && syncDir();
}

void clearJournal()
{
    QFile::remove(journalPath);
    syncDir();
}

QString accountMark(const QByteArray &user)
{
    const struct spwd *entry = ::getspnam(user.constData());
    return entry && entry->sp_pwdp
        ? QString::fromLatin1(QCryptographicHash::hash(entry->sp_pwdp, QCryptographicHash::Sha256).toHex())
        : QString();
}

// Removes one side of a change, only while the other side is certainly
// still there: the slot kept has to be the very one the journal wrote down.
bool settle(const QJsonObject &entry, bool keepNew)
{
    bool all = true;
    const QJsonArray disks = entry.value(QLatin1String("disks")).toArray();
    for (const auto &value : disks) {
        const QJsonObject disk = value.toObject();
        const QString device = disk.value(QLatin1String("device")).toString();
        const int oldSlot = disk.value(QLatin1String("old")).toInt(-1);
        const int newSlot = disk.value(QLatin1String("new")).toInt(-1);
        const QString oldSalt = disk.value(QLatin1String("oldSalt")).toString();
        const QString newSalt = disk.value(QLatin1String("newSalt")).toString();
        const Header now = header(device);
        const int kept = keepNew ? newSlot : oldSlot;
        const int gone = keepNew ? oldSlot : newSlot;
        const QString keptSalt = keepNew ? newSalt : oldSalt;
        const QString goneSalt = keepNew ? oldSalt : newSalt;
        if (!now.read) {
            all = false;
            continue;
        }
        if (kept == gone || !now.salts.contains(gone)) {
            continue;
        }
        if (keptSalt.isEmpty() || now.salts.value(kept) != keptSalt || now.withToken.contains(gone)
            || (!goneSalt.isEmpty() && now.salts.value(gone) != goneSalt)) {
            qWarning("the disk's keys are not as they were left, so none was removed from %s", qPrintable(device));
            continue;
        }
        all = killSlot(device, gone) && all;
        reached("one-removed");
    }
    return all;
}

void finishEarlier()
{
    QFile file(journalPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject entry = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    const QString before = entry.value(QLatin1String("account")).toString();
    const QString now = accountMark(entry.value(QLatin1String("user")).toString().toUtf8());
    // An account that is gone says nothing about which password is known,
    // so both stay.
    if (before.isEmpty() || now.isEmpty() || settle(entry, now != before)) {
        clearJournal();
    }
}
}

bool DiskPassword::opensDisk(const QByteArray &password)
{
    const QStringList all = devices();
    for (const QString &device : all) {
        if (passwordSlot(device, header(device), password) >= 0) {
            return true;
        }
    }
    return false;
}

DiskPassword::Result DiskPassword::change(const QByteArray &user, const QByteArray &current, const QByteArray &next,
                                          const std::function<bool()> &changeAccount)
{
    const Lock lock(true);
    if (!lock.held()) {
        return Result::DiskRefused;
    }
    finishEarlier();
    const QString mark = accountMark(user);
    QJsonArray disks;
    const QStringList all = devices();
    for (const QString &device : all) {
        const Header known = header(device);
        const int slot = passwordSlot(device, known, current);
        if (slot < 0) {
            continue;
        }
        int free = 0;
        while (free < slotCount && known.salts.contains(free)) {
            ++free;
        }
        if (free == slotCount || known.salts.value(slot).isEmpty()) {
            return Result::DiskRefused;
        }
        disks.append(QJsonObject{{QStringLiteral("device"), device},
                                 {QStringLiteral("old"), slot},
                                 {QStringLiteral("oldSalt"), known.salts.value(slot)},
                                 {QStringLiteral("new"), free}});
    }
    if (disks.isEmpty() || mark.isEmpty()) {
        return Result::DiskRefused;
    }

    QJsonObject entry{{QStringLiteral("user"), QString::fromUtf8(user)}, {QStringLiteral("account"), mark}, {QStringLiteral("disks"), disks}};
    if (!writeJournal(entry)) {
        clearJournal();
        return Result::DiskRefused;
    }
    const auto undo = [&entry] {
        if (settle(entry, false)) {
            clearJournal();
        }
    };
    reached("journal");
    for (int i = 0; i < disks.size(); ++i) {
        QJsonObject disk = disks.at(i).toObject();
        const QString device = disk.value(QLatin1String("device")).toString();
        const int slot = disk.value(QLatin1String("new")).toInt();
        const bool added = addKey(device, current, next, slot);
        reached("added");
        disk.insert(QStringLiteral("newSalt"), header(device).salts.value(slot));
        disks.replace(i, disk);
        entry.insert(QStringLiteral("disks"), disks);
        if (!added || !opens(device, next, slot) || !writeJournal(entry)) {
            undo();
            return Result::DiskRefused;
        }
    }
    ::sync();
    reached("tested");

    if (!changeAccount()) {
        undo();
        return Result::AccountRefused;
    }
    ::sync();
    reached("account");

    for (const auto &value : std::as_const(disks)) {
        const QJsonObject disk = value.toObject();
        if (!opens(disk.value(QLatin1String("device")).toString(), next, disk.value(QLatin1String("new")).toInt())) {
            return Result::OldKeyLeft;
        }
    }
    if (!settle(entry, true)) {
        return Result::OldKeyLeft;
    }
    reached("removed");
    clearJournal();
    return Result::Changed;
}

void DiskPassword::resume()
{
    const Lock lock(false);
    if (lock.held()) {
        finishEarlier();
    }
}
