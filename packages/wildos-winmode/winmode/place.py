"""Which drive Windows is kept on. Windows' disk, its saved memory and what
setup downloads are big, so they can go on another drive of this PC, chosen
as Windows mode is set up. Everything small (the record of the setup, the
definition, the log, the secrets) stays in config.STATE_DIR, so Windows mode
still knows it is set up, and can say what is wrong, when that drive isn't
there.

On the system drive there is no record here and nothing is different from
before the choice existed.

This service is root and the choice comes from a person's program, so only
the id of a drive this module lists itself is ever accepted, never a path.
The folder is made and checked through open descriptors, so nobody can swap
it for a link while that happens.
"""

import array
import contextlib
import errno
import fcntl
import os
import re
import shutil
import stat
import subprocess
import sys

from . import config

SYSTEM = "system"
# At the top of the chosen drive, with a folder inside for each Windows mode
# that was ever set up there. The outer one can be locked (see _lock), the
# inner one is where files come and go. The names matter to AppArmor: libvirt's
# helper refuses hidden folders one level inside /home.
FOLDER = "wildos-winmode"
INNER = re.compile(r"windows(-\d+)?")
FILESYSTEMS = ("btrfs", "ext4", "xfs")
# Parts of the system with a partition of their own: Rewind, updates and
# restarts treat them as theirs.
NOT_THESE = ("/boot", "/dev", "/efi", "/etc", "/proc", "/root", "/run", "/snap", "/.snapshots", "/swap", "/sys", "/tmp",
             "/usr", "/var")
# Block devices that aren't a drive in this PC.
VIRTUAL = re.compile(r"(loop|nbd|zram|ram|rbd|drbd)\d")

MOUNTINFO = "/proc/self/mountinfo"
FSTAB = "/etc/fstab"
SYS = "/sys"
UDEV = "/run/udev/data"
OWNER = 0

GONE = ("Windows is kept on another drive in this PC, and Onyz OS can't find it. Check the drive is connected and restart "
        "the PC, then try again.")
UNKNOWN = "That drive can't be used for Windows mode any more. Choose another one."
TAKEN = ("That drive has a folder called wildos-winmode that Windows mode didn't make. Rename the folder, or choose "
         "another drive.")
FAILED = "Windows mode couldn't make its folder on that drive. Choose another one."

# linux/fs.h
FS_IOC_GETFLAGS = 0x80086601
FS_IOC_SETFLAGS = 0x40086602
IMMUTABLE = 0x00000010
NOCOW = 0x00800000


class Missing(RuntimeError):
    """The drive Windows is kept on isn't there, or its folder isn't."""

    def __init__(self, why):
        super().__init__(GONE)
        self.why = why


class Refused(RuntimeError):
    """The folder can't be made safely; the text is for the person."""


def log(*parts):
    print("place:", *parts, file=sys.stderr, flush=True)


# What is recorded, and where things are.
def _record_file():
    return os.path.join(config.STATE_DIR, "place.json")


def record():
    """{uuid, mount, name} of the other drive Windows is kept on, or None
    when it is on the system drive."""
    rec = config.read_json(_record_file())
    if not isinstance(rec, dict) or not all(isinstance(rec.get(k), str) and rec[k] for k in ("uuid", "mount", "name")):
        return None
    return rec


def folder():
    rec = record()
    return os.path.join(rec["mount"], FOLDER, rec["name"]) if rec else config.STATE_DIR


def disk():
    return os.path.join(folder(), "windows.qcow2")


def _link():
    return os.path.join(config.STATE_DIR, "windows.qcow2")


# The drives.
def _unescape(text):
    return re.sub(r"\\([0-7]{3})", lambda m: chr(int(m.group(1), 8)), text)


def _read(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read().strip()
    except OSError:
        return ""


def _mounts():
    """What is mounted, by mount point; the last one on a point is the one
    that shows."""
    out = {}
    for line in _read(MOUNTINFO).splitlines():
        fields = line.split()
        if "-" not in fields:
            continue
        i = fields.index("-")
        if len(fields) < i + 4:
            continue
        point = _unescape(fields[4])
        out[point] = {"mount": point, "dev": fields[2], "root": _unescape(fields[3]), "options": fields[5].split(","),
                      "type": fields[i + 1], "source": _unescape(fields[i + 2]), "super": fields[i + 3].split(",")}
    return out


def _device(m):
    """"major:minor" of the block device behind a mount. Btrfs gives its
    mounts a number of their own, so it is asked of the device itself."""
    if m["type"] != "btrfs":
        return m["dev"]
    try:
        st = os.stat(m["source"])
    except OSError:
        return ""
    return f"{os.major(st.st_rdev)}:{os.minor(st.st_rdev)}" if stat.S_ISBLK(st.st_mode) else ""


def _udev(dev):
    out = {}
    for line in _read(os.path.join(UDEV, "b" + dev)).splitlines():
        if line.startswith("E:") and "=" in line:
            k, v = line[2:].split("=", 1)
            out[k] = v
    return out


def _label(facts):
    raw = re.sub(r"\\x([0-9a-fA-F]{2})", lambda m: chr(int(m.group(1), 16)), facts.get("ID_FS_LABEL_ENC", ""))
    try:
        raw = raw.encode("latin-1").decode("utf-8")
    except UnicodeError:
        pass
    return raw.strip()


def _at_startup():
    """The mount points fstab mounts as the PC starts."""
    out = set()
    for line in _read(FSTAB).splitlines():
        fields = line.split()
        if len(fields) < 4 or fields[0].startswith("#"):
            continue
        options = fields[3].split(",")
        if "noauto" not in options and "bind" not in options and "rbind" not in options:
            out.add(os.path.normpath(_unescape(fields[1])))
    return out


def _fixed(where, seen=None):
    """Whether a block device (its folder in /sys) is a drive that stays in
    this PC, through any partition, encryption, LVM or RAID in between.
    Never USB, a memory card, a network drive or an image file: Windows
    would lose its disk under it."""
    where = os.path.realpath(where)
    seen = seen or set()
    if where in seen or not os.path.isdir(where):
        return False
    seen = seen | {where}
    if VIRTUAL.match(os.path.basename(where)):
        return False
    slaves = os.path.join(where, "slaves")
    under = os.listdir(slaves) if os.path.isdir(slaves) else []
    if under:
        return all(_fixed(os.path.join(slaves, s), seen) for s in under)
    if os.path.exists(os.path.join(where, "partition")):
        return _fixed(os.path.dirname(where), seen)
    if re.search(r"/usb\d+/|/session\d+/|/rport-", where) or _read(os.path.join(where, "removable")) == "1":
        return False
    if _read(os.path.join(where, "device", "type")) == "SD":
        return False
    if "/nvme-subsystem/" in where:
        # Linux's own name for an NVMe drive, whichever way it is connected.
        subsystem = os.path.dirname(where)
        ways = [_read(os.path.join(subsystem, n, "transport")) for n in os.listdir(subsystem) if re.fullmatch(r"nvme\d+", n)]
        return bool(ways) and all(w == "pcie" for w in ways)
    if "/virtual/" in where:
        return False
    # Thunderbolt drives: the kernel marks what is past an external port.
    up = os.path.dirname(where)
    while len(up) > len(SYS):
        if _read(os.path.join(up, "removable")) == "removable":
            return False
        up = os.path.dirname(up)
    return True


def _devices(m, dev, uuid):
    """The /sys folders of every device a file system is on: btrfs can have
    several."""
    if m["type"] == "btrfs":
        many = os.path.join(SYS, "fs/btrfs", uuid, "devices")
        try:
            names = os.listdir(many)
        except OSError:
            names = []
        if names:
            return [os.path.join(many, n) for n in names]
    return [os.path.join(SYS, "dev/block", dev)]


def _safe_path(mount):
    """Whether only root decides where this mount point leads, and QEMU's
    own account can get there. The top of the drive itself may be a
    person's: _lock sees to that."""
    path = mount
    while path != "/":
        path = os.path.dirname(path)
        try:
            st = os.lstat(path)
        except OSError:
            return False
        if not stat.S_ISDIR(st.st_mode) or st.st_uid not in (0, OWNER) or st.st_mode & 0o022 or not st.st_mode & 0o001:
            return False
    try:
        st = os.lstat(mount)
    except OSError:
        return False
    return stat.S_ISDIR(st.st_mode) and bool(st.st_mode & 0o001)


def _system_device(mounts):
    path = os.path.realpath(config.STATE_DIR)
    while path not in mounts and path != "/":
        path = os.path.dirname(path)
    m = mounts.get(path)
    return _device(m) if m else ""


def drives():
    """Where Windows can be kept: the system drive first, then each other
    drive of this PC that is there from start-up on. {id, system, mount,
    label, free, chosen}, free in bytes."""
    mounts = _mounts()
    rec = record()
    out = [{"id": SYSTEM, "system": True, "mount": "/", "label": "", "free": _free(config.STATE_DIR), "chosen": False}]
    system = _system_device(mounts)
    taken = {system}
    startup = _at_startup()
    # The shortest path first, for a drive that is mounted in several places.
    for m in sorted(mounts.values(), key=lambda m: (len(m["mount"]), m["mount"])):
        point = m["mount"]
        if m["type"] not in FILESYSTEMS or point not in startup or point == "/":
            continue
        if any(point == n or point.startswith(n + "/") for n in NOT_THESE):
            continue
        if "ro" in m["options"] or "ro" in m["super"] or (m["type"] != "btrfs" and m["root"] != "/"):
            continue
        dev = _device(m)
        facts = _udev(dev) if dev else {}
        uuid = facts.get("ID_FS_UUID", "")
        if not system or not dev or not uuid or dev in taken:
            continue
        if not all(_fixed(d) for d in _devices(m, dev, uuid)) or not _safe_path(point):
            continue
        taken.add(dev)
        out.append({"id": uuid, "system": False, "mount": point, "label": _label(facts), "free": _free(point),
                    "chosen": bool(rec) and rec["uuid"] == uuid and rec["mount"] == point})
    return out


def _free(path):
    while not os.path.exists(path) and path != "/":
        path = os.path.dirname(path)
    try:
        return shutil.disk_usage(path).free
    except OSError:
        return 0


# The folder.
def _flags(fd, add=0, take=0):
    """Changes a folder's flags; True when they weren't so already."""
    buf = array.array("i", [0])
    fcntl.ioctl(fd, FS_IOC_GETFLAGS, buf, True)
    want = (buf[0] | add) & ~take
    if want != buf[0]:
        fcntl.ioctl(fd, FS_IOC_SETFLAGS, array.array("i", [want]), True)
    return want != buf[0]


@contextlib.contextmanager
def _opened(name, at=None):
    fd = os.open(name, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC, dir_fd=at)
    try:
        yield fd
    finally:
        os.close(fd)


def _root_only(fd):
    st = os.fstat(fd)
    return st.st_uid == OWNER and not st.st_mode & 0o022


def _make_private(fd):
    """Root's alone, with a way through for QEMU, which runs as an account of
    its own. Access lists go too: the top of a person's drive can hand its
    own on to every folder made in it."""
    for name in ("system.posix_acl_default", "system.posix_acl_access"):
        try:
            os.removexattr(fd, name)
        except OSError as e:
            if e.errno not in (errno.ENODATA, errno.EOPNOTSUPP):
                raise
    os.fchown(fd, OWNER, OWNER if OWNER == 0 else -1)
    os.fchmod(fd, 0o711)


def _lock(top, outer):
    """On a drive whose top folder belongs to a person, that person could
    rename Windows mode's folder and put another in its place, for a root
    service to write to. The immutable flag stops that, for this one folder
    and not for what is inside the one in it. The caller then checks the
    folder is still where it should be."""
    if not _root_only(top) and _flags(outer, add=IMMUTABLE):
        # A rename that was let through just before the flag could still be
        # finishing. Making something beside it waits for that, whether or
        # not it works.
        try:
            os.mkdir(FOLDER + ".new", dir_fd=top)
            os.rmdir(FOLDER + ".new", dir_fd=top)
        except OSError:
            pass


def _same(path, fd):
    try:
        a, b = os.lstat(path), os.fstat(fd)
    except OSError:
        return False
    return (a.st_dev, a.st_ino) == (b.st_dev, b.st_ino)


def _make(mount, btrfs):
    """Makes the folder on a drive and returns the inner one's name. One left
    by an earlier Onyz OS is kept beside it: that Windows is someone's, and
    nothing here can ask them about it."""
    with _opened(mount) as top:
        try:
            os.mkdir(FOLDER, 0o711, dir_fd=top)
        except FileExistsError:
            pass
        try:
            outer = os.open(FOLDER, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC, dir_fd=top)
        except OSError as e:
            raise Refused(TAKEN) from e
        try:
            there = os.listdir(outer)
            if os.fstat(outer).st_uid != OWNER or not all(INNER.fullmatch(n) for n in there):
                raise Refused(TAKEN)
            if there:
                _flags(outer, take=IMMUTABLE)
                log("leaving what an earlier Windows mode kept on that drive:", ", ".join(sorted(there)))
            _make_private(outer)
            name, n = "windows", 1
            while name in there:
                n += 1
                name = f"windows-{n}"
            made = False
            if btrfs:
                # A subvolume of its own stays out of any snapshot of the
                # drive, which would keep every old copy of Windows' disk.
                try:
                    made = subprocess.run(["btrfs", "subvolume", "create", f"/proc/self/fd/{outer}/{name}"],
                                          pass_fds=(outer,), capture_output=True).returncode == 0
                except OSError as e:
                    log("a plain folder instead of a subvolume:", e)
            if not made:
                os.mkdir(name, 0o711, dir_fd=outer)
            with _opened(name, outer) as inner:
                _make_private(inner)
                if btrfs:
                    # As the installer does for the system drive: copy on
                    # write breaks a disk image into pieces.
                    try:
                        _flags(inner, add=NOCOW)
                    except OSError as e:
                        log("copy on write stays on for Windows' disk:", e)
            try:
                _lock(top, outer)
            except OSError as e:
                log("the folder couldn't be locked:", e)
                os.rmdir(name, dir_fd=outer)
                raise Refused(FAILED) from e
            if not _same(os.path.join(mount, FOLDER), outer):
                raise Refused(TAKEN)
            return name
        finally:
            os.close(outer)


def choose(drive):
    """Keeps Windows on the drive with this id from now on: "" or why not.
    Only while there is no Windows yet; the caller sees to that."""
    now = record()
    if drive in (None, "", SYSTEM):
        if now:
            leave()
        elif os.path.islink(_link()):
            os.remove(_link())
        return ""
    if now and now["uuid"] == drive and not missing():
        return ""
    found = next((d for d in drives() if not d["system"] and d["id"] == drive), None)
    if not found:
        return UNKNOWN
    if now:
        leave()
    kind = _mounts()[found["mount"]]["type"]
    try:
        name = _make(found["mount"], kind == "btrfs")
    except Refused as e:
        return str(e)
    except OSError as e:
        log("making the folder:", e)
        return FAILED
    os.makedirs(config.STATE_DIR, exist_ok=True)
    config.write_json(_record_file(), {"uuid": drive, "mount": found["mount"], "name": name})
    # Backup and Settings look for Windows' disk here. Replaces what a setup
    # that never finished left; setup starts from a disk of its own anyway.
    tmp = _link() + ".new"
    if os.path.lexists(tmp):
        os.remove(tmp)
    os.symlink(disk(), tmp)
    os.replace(tmp, _link())
    log("Windows is kept in", folder())
    return ""


def require():
    """Raises Missing unless the drive Windows is kept on is there, mounted,
    with Windows mode's own folder on it. Everything that starts or makes a
    Windows asks this first, so none is ever made in the bare folder an
    absent drive leaves behind."""
    rec = record()
    if not rec:
        return
    m = _mounts().get(rec["mount"])
    if not m:
        raise Missing(f"nothing is mounted at {rec['mount']}")
    if _udev(_device(m)).get("ID_FS_UUID") != rec["uuid"]:
        raise Missing(f"another drive is mounted at {rec['mount']}")
    if "ro" in m["options"] or "ro" in m["super"]:
        raise Missing(f"{rec['mount']} is read-only")
    try:
        with _opened(rec["mount"]) as top, _opened(FOLDER, top) as outer, _opened(rec["name"], outer) as inner:
            if not _root_only(outer) or not _root_only(inner):
                raise Missing(f"{folder()} isn't Windows mode's own any more")
            # Someone may have been given the drive's top folder since.
            _lock(top, outer)
            if not _same(os.path.join(rec["mount"], FOLDER), outer):
                raise Missing(f"{folder()} changed while it was looked at")
    except OSError as e:
        raise Missing(f"{folder()}: {e}") from e


def missing():
    """Why the drive can't be used now, or ""."""
    try:
        require()
    except Missing as e:
        return e.why
    return ""


def leave():
    """Deletes what is kept on the other drive and goes back to the system
    drive. False when the drive isn't there, so its files stay on it."""
    rec = record()
    if not rec:
        return True
    gone = missing()
    if gone:
        log("Windows' files stay on the drive that isn't there:", gone)
    else:
        try:
            with _opened(rec["mount"]) as top:
                with _opened(FOLDER, top) as outer:
                    try:
                        _flags(outer, take=IMMUTABLE)
                    except OSError as e:
                        log("unlocking the folder:", e)
                    # An emptied subvolume goes with rmdir like any folder.
                    shutil.rmtree(rec["name"], dir_fd=outer)
                    left = os.listdir(outer)
                    if left:
                        _lock(top, outer)
                if not left:
                    os.rmdir(FOLDER, dir_fd=top)
        except OSError as e:
            gone = str(e)
            log("clearing the other drive:", e)
    for path in (_record_file(), _link()):
        if os.path.lexists(path) and (path != _link() or os.path.islink(path)):
            os.remove(path)
    return not gone


# Windows' memory, saved while it is off. libvirt's own managed save always
# goes to /var/lib/libvirt, several GB of the system drive someone moved
# Windows off because it is small, so on another drive it is saved beside
# Windows' disk instead (virsh.py).
def memory_file():
    return os.path.join(folder(), "memory.save") if record() else None


def _disk_stamp():
    try:
        st = os.stat(disk())
    except OSError:
        return None
    return [st.st_mtime_ns, st.st_size]


def saved_memory():
    """The saved memory's file, or None. Only with Windows' disk exactly as
    it was left: loaded on a disk that has been used since, it would ruin
    what is on it."""
    path = memory_file()
    if not path or not os.path.isfile(path):
        return None
    stamp = _disk_stamp()
    kept = config.read_json(path + ".json")
    return path if stamp and isinstance(kept, dict) and kept.get("disk") == stamp else None


def memory_saved():
    """Called once the save is whole; without this it doesn't count."""
    path = memory_file()
    os.chmod(path, 0o600)
    config.write_json(path + ".json", {"disk": _disk_stamp()}, 0o600)


def forget_memory():
    path = memory_file()
    for p in (path + ".json", path) if path else ():
        try:
            os.remove(p)
        except OSError:
            pass
