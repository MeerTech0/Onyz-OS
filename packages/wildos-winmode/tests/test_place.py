"""Which drive Windows is kept on (winmode/place.py): which drives are
offered, the folder made on one, a drive that isn't there, and the saved
memory beside Windows' disk."""

import os
import shutil
import tempfile
import unittest
from unittest import mock

from winmode import config, place, problems, setup, virsh

GB = 1000 ** 3


class Pc:
    """A made-up PC: its mounts, fstab, /sys and udev facts in a temporary
    folder, with real folders where the drives are mounted."""

    def __init__(self, tmp):
        self.tmp = tmp
        self.state = self.dir("state")
        self.mountinfo, self.fstab = [], []
        self.patches = [mock.patch.object(config, "STATE_DIR", self.state),
                        mock.patch.object(place, "MOUNTINFO", self.path("mountinfo")),
                        mock.patch.object(place, "FSTAB", self.path("fstab")),
                        mock.patch.object(place, "SYS", self.dir("sys")),
                        mock.patch.object(place, "UDEV", self.dir("udev")),
                        # The tests' own folder is in /tmp.
                        mock.patch.object(place, "NOT_THESE", tuple(p for p in place.NOT_THESE if p != "/tmp")),
                        mock.patch.object(place, "OWNER", os.getuid()),
                        mock.patch.object(place, "_safe_path", lambda mount: mount not in self.unsafe),
                        mock.patch.object(place, "_flags", self.flags),
                        mock.patch.object(place, "log", lambda *a: self.logged.append(" ".join(map(str, a)))),
                        mock.patch.object(place, "_free", lambda p: self.free.get(p, 100 * GB))]
        self.unsafe, self.logged, self.flagged, self.free = set(), [], [], {}
        self.flags_fail = False
        for p in self.patches:
            p.start()
        # The system drive, with the state folder on it.
        self.mount(self.state, "8:1", "pci0000:00/ata1/block/sda", "uuid-system", startup=True)

    def stop(self):
        for p in self.patches:
            p.stop()

    def path(self, *parts):
        return os.path.join(self.tmp, *parts)

    def dir(self, *parts):
        os.makedirs(self.path(*parts), exist_ok=True)
        return self.path(*parts)

    def flags(self, fd, add=0, take=0):
        if self.flags_fail:
            raise OSError(1, "Operation not permitted")
        self.flagged.append((os.readlink(f"/proc/self/fd/{fd}"), add, take))

    def device(self, dev, disk, partition="1", **files):
        """A disk under /sys/devices, with a partition that has this number."""
        where = self.dir("sys/devices", disk)
        part = self.dir("sys/devices", disk, os.path.basename(disk) + partition)
        for name, text in {"removable": "0", **files}.items():
            os.makedirs(os.path.dirname(os.path.join(where, name)), exist_ok=True)
            with open(os.path.join(where, name), "w") as f:
                f.write(text + "\n")
        with open(os.path.join(part, "partition"), "w") as f:
            f.write(partition)
        self.block(dev, part)
        return part

    def block(self, dev, where):
        self.dir("sys/dev/block")
        os.symlink(where, self.path("sys/dev/block", dev))

    def mount(self, point, dev, disk, uuid, kind="ext4", label="", startup=True, options="rw,relatime", fstab="defaults",
              root="/", **files):
        if disk:
            self.device(dev, disk, **files)
        with open(self.path("udev", "b" + dev), "w") as f:
            f.write(f"S:disk/by-uuid/{uuid}\nE:ID_FS_UUID={uuid}\nE:ID_FS_LABEL_ENC={label}\n")
        shown = point.replace(" ", "\\040")
        self.mountinfo.append(f"30 1 {dev} {root} {shown} {options} shared:1 - {kind} /dev/x rw")
        if startup:
            self.fstab.append(f"UUID={uuid} {shown} {kind} {fstab} 0 2")
        self.write()
        return point

    def unmount(self, point):
        self.mountinfo = [m for m in self.mountinfo if m.split()[4] != point]
        self.write()

    def write(self):
        for name, lines in (("mountinfo", self.mountinfo), ("fstab", ["# made up"] + self.fstab)):
            with open(self.path(name), "w") as f:
                f.write("\n".join(lines) + "\n")

    def data(self, name="data", dev="8:17", **more):
        return self.mount(self.dir("drives", name), dev, "pci0000:00/ata2/block/sdb", "uuid-" + name, **more)


class PcCase(unittest.TestCase):
    def setUp(self):
        self.tmp = os.path.realpath(tempfile.mkdtemp())
        self.pc = Pc(self.tmp)
        self.paths = {k: getattr(setup, k) for k in ("CACHE", "WINDOWS_ISO", "VIRTIO", "PAYLOAD", "DISK")}
        self.addCleanup(self.put_back)
        setup.keep_files_in(self.pc.state)

    def put_back(self):
        for k, v in self.paths.items():
            setattr(setup, k, v)
        self.pc.stop()
        shutil.rmtree(self.tmp, ignore_errors=True)

    def ids(self):
        return [d["id"] for d in place.drives()]


class DrivesTest(PcCase):
    def test_a_second_drive_is_offered_after_the_system_one(self):
        point = self.pc.data(label="Big\\x20drive")
        self.pc.free[point] = 700 * GB
        self.pc.free[self.pc.state] = 18 * GB
        self.assertEqual(place.drives(), [
            {"id": "system", "system": True, "mount": "/", "label": "", "free": 18 * GB, "chosen": False},
            {"id": "uuid-data", "system": False, "mount": point, "label": "Big drive", "free": 700 * GB, "chosen": False}])

    def test_folders_on_the_system_drive_are_not_another_drive(self):
        self.pc.mount(self.pc.dir("home"), "8:1", None, "uuid-system")
        self.assertEqual(self.ids(), ["system"])

    def test_only_what_mounts_at_start_up_counts(self):
        self.pc.data(startup=False)
        self.assertEqual(self.ids(), ["system"])
        self.pc.fstab.append(f"UUID=uuid-data {self.tmp}/drives/data ext4 noauto,defaults 0 2")
        self.pc.write()
        self.assertEqual(self.ids(), ["system"])

    def test_windows_partitions_and_network_drives_never_count(self):
        for kind in ("ntfs", "ntfs3", "fuseblk", "vfat", "exfat", "cifs", "nfs4", "btrfs-ish"):
            with self.subTest(kind):
                self.pc.unmount(self.pc.path("drives", "data"))
                shutil.rmtree(self.pc.path("sys/dev/block/8:17"), ignore_errors=True)
                if os.path.lexists(self.pc.path("sys/dev/block/8:17")):
                    os.remove(self.pc.path("sys/dev/block/8:17"))
                self.pc.data(kind=kind)
                self.assertEqual(self.ids(), ["system"])

    def test_read_only_does_not_count(self):
        self.pc.data(options="ro,relatime")
        self.assertEqual(self.ids(), ["system"])

    def test_part_of_a_drive_mounted_elsewhere_does_not_count(self):
        self.pc.data(root="/some/folder")
        self.assertEqual(self.ids(), ["system"])

    def test_a_place_others_control_does_not_count(self):
        self.pc.unsafe.add(self.pc.data())
        self.assertEqual(self.ids(), ["system"])

    def test_the_systems_own_partitions_do_not_count(self):
        for point in ("/boot", "/var/log", "/usr", "/", "/.snapshots"):
            self.pc.mount(point, "8:33", None, "uuid-x")
        self.pc.device("8:33", "pci0000:00/ata3/block/sdc")
        self.assertEqual(self.ids(), ["system"])

    def test_a_space_in_the_mount_point(self):
        self.pc.mount(self.pc.dir("drives", "My data"), "8:17", "pci0000:00/ata2/block/sdb", "uuid-data")
        self.assertEqual(place.drives()[1]["mount"], self.pc.path("drives", "My data"))


class FixedTest(PcCase):
    def fixed(self, disk, **files):
        part = self.pc.device("9:9", disk, **files)
        return place._fixed(part)

    def test_drives_inside_the_pc(self):
        self.assertTrue(self.fixed("pci0000:00/0000:00:1f.2/ata2/host1/block/sdb"))
        self.assertTrue(place._fixed(self.pc.device("9:8", "pci0000:00/0000:01:00.0/nvme/nvme0/nvme0n1", "p1")))

    def test_usb(self):
        self.assertFalse(self.fixed("pci0000:00/0000:00:14.0/usb2/2-1/2-1:1.0/host6/block/sdc"))

    def test_removable_and_memory_card(self):
        self.assertFalse(self.fixed("pci0000:00/ata9/block/sdd", removable="1"))
        self.assertFalse(place._fixed(self.pc.device("9:7", "pci0000:00/mmc_host/mmc0/block/mmcblk0", "p1", **{"device/type": "SD"})))
        self.assertTrue(place._fixed(self.pc.device("9:6", "pci0000:00/mmc_host/mmc1/block/mmcblk1", "p1", **{"device/type": "MMC"})))

    def test_thunderbolt(self):
        part = self.pc.device("9:9", "pci0000:00/0000:3a:00.0/nvme/nvme1/nvme1n1", "p1")
        with open(self.pc.path("sys/devices/pci0000:00/0000:3a:00.0/removable"), "w") as f:
            f.write("removable\n")
        self.assertFalse(place._fixed(part))

    def test_iscsi_and_network_block_devices(self):
        self.assertFalse(self.fixed("platform/host9/session1/target9:0:0/block/sde"))
        self.assertFalse(place._fixed(self.pc.dir("sys/devices/virtual/block/nbd0")))
        self.assertFalse(place._fixed(self.pc.dir("sys/devices/virtual/block/loop3")))

    def test_encryption_is_what_is_under_it(self):
        inside = self.pc.device("9:1", "pci0000:00/ata2/block/sdb")
        usb = self.pc.device("9:2", "pci0000:00/usb1/1-1/block/sdf")
        crypt = self.pc.dir("sys/devices/virtual/block/dm-0")
        slaves = self.pc.dir("sys/devices/virtual/block/dm-0/slaves")
        os.symlink(inside, os.path.join(slaves, "sdb1"))
        self.assertTrue(place._fixed(crypt))
        os.symlink(usb, os.path.join(slaves, "sdf1"))
        self.assertFalse(place._fixed(crypt))

    def test_nvme_under_its_shared_name(self):
        where = "virtual/nvme-subsystem/nvme-subsys0"
        part = self.pc.device("9:9", where + "/nvme0n1", "p1")
        ways = self.pc.dir("sys/devices", where, "nvme0")
        for transport, expected in (("pcie", True), ("tcp", False)):
            with open(os.path.join(ways, "transport"), "w") as f:
                f.write(transport + "\n")
            self.assertEqual(place._fixed(part), expected)


class SafePathTest(unittest.TestCase):
    def safe(self, **changed):
        """/mnt/data as root's, with changes: {folder: (uid, mode)}."""
        facts = {"/": (0, 0o755), "/mnt": (0, 0o755), "/mnt/data": (0, 0o755)}
        facts.update({k.replace("_", "/"): v for k, v in changed.items()})

        def lstat(path):
            uid, mode = facts[path]
            return os.stat_result((mode if mode > 0o7777 else 0o040000 | mode, 1, 1, 1, uid, 0, 0, 0, 0, 0))
        with mock.patch.object(place.os, "lstat", lstat):
            return place._safe_path("/mnt/data")

    def test_roots_all_the_way(self):
        self.assertTrue(self.safe())

    def test_the_top_of_the_drive_can_be_a_persons(self):
        self.assertTrue(self.safe(_mnt_data=(1000, 0o775)))

    def test_nothing_above_it_can(self):
        self.assertFalse(self.safe(_mnt=(1000, 0o755)))
        self.assertFalse(self.safe(_mnt=(0, 0o777)))
        self.assertFalse(self.safe(_mnt=(0, 0o120777)))

    def test_windows_own_account_must_get_there(self):
        self.assertFalse(self.safe(_mnt_data=(1000, 0o700)))
        self.assertFalse(self.safe(_mnt=(0, 0o750)))


class ChooseTest(PcCase):
    def setUp(self):
        super().setUp()
        self.point = self.pc.data()
        self.kept = os.path.join(self.point, "wildos-winmode", "windows")

    def test_nothing_is_recorded_for_the_system_drive(self):
        for drive in (None, "", "system"):
            self.assertEqual(place.choose(drive), "")
        self.assertIsNone(place.record())
        self.assertEqual(place.folder(), self.pc.state)
        self.assertEqual(os.listdir(self.pc.state), [])
        place.require()

    def test_the_folder_is_roots_alone(self):
        self.assertEqual(place.choose("uuid-data"), "")
        self.assertEqual(place.folder(), self.kept)
        for path in (self.kept, os.path.dirname(self.kept)):
            self.assertEqual(os.stat(path).st_mode & 0o7777, 0o711)
        self.assertEqual(os.readlink(os.path.join(self.pc.state, "windows.qcow2")), os.path.join(self.kept, "windows.qcow2"))
        place.require()
        self.assertTrue(place.drives()[1]["chosen"])

    def test_a_path_or_an_unknown_drive_is_turned_down(self):
        for asked in (self.point, "/etc", "../..", "uuid-system", "uuid-nope", 7, {"mount": self.point}):
            self.assertEqual(place.choose(asked), place.UNKNOWN)
        self.assertIsNone(place.record())
        self.assertEqual(os.listdir(self.point), [])

    def test_a_link_in_its_place_is_never_followed(self):
        elsewhere = self.pc.dir("elsewhere")
        os.symlink(elsewhere, os.path.join(self.point, "wildos-winmode"))
        self.assertEqual(place.choose("uuid-data"), place.TAKEN)
        self.assertEqual(os.listdir(elsewhere), [])
        self.assertIsNone(place.record())

    def test_someone_elses_folder_is_left_alone(self):
        os.makedirs(os.path.join(self.point, "wildos-winmode", "photos"))
        self.assertEqual(place.choose("uuid-data"), place.TAKEN)
        self.assertEqual(os.listdir(os.path.join(self.point, "wildos-winmode")), ["photos"])

    def test_a_folder_another_account_made_is_turned_down(self):
        os.makedirs(os.path.join(self.point, "wildos-winmode"))
        with mock.patch.object(place, "OWNER", os.getuid() + 1):
            self.assertEqual(place.choose("uuid-data"), place.TAKEN)

    def test_an_earlier_windows_is_kept(self):
        old = self.pc.dir("drives", "data", "wildos-winmode", "windows")
        with open(os.path.join(old, "windows.qcow2"), "w") as f:
            f.write("someone's Windows")
        self.assertEqual(place.choose("uuid-data"), "")
        self.assertEqual(place.record()["name"], "windows-2")
        self.assertTrue(place.leave())
        self.assertEqual(os.listdir(old), ["windows.qcow2"])

    def test_a_drive_of_ones_own_gets_the_folder_locked(self):
        os.chmod(self.point, 0o755)
        place.choose("uuid-data")
        outer = os.path.dirname(self.kept)
        self.assertNotIn((outer, place.IMMUTABLE, 0), self.pc.flagged)
        # The top handed to someone after setup: locked before it is used.
        os.chmod(self.point, 0o777)
        place.require()
        self.assertIn((outer, place.IMMUTABLE, 0), self.pc.flagged)

    def test_no_lock_no_windows(self):
        os.chmod(self.point, 0o777)
        self.pc.flags_fail = True
        self.assertEqual(place.choose("uuid-data"), place.FAILED)
        self.assertIsNone(place.record())

    def test_leaving_clears_the_drive(self):
        place.choose("uuid-data")
        os.makedirs(os.path.join(self.kept, "cache"))
        self.assertTrue(place.leave())
        self.assertEqual(os.listdir(self.point), [])
        self.assertEqual(os.listdir(self.pc.state), [])
        self.assertEqual(place.folder(), self.pc.state)

    def test_choosing_the_same_drive_again_keeps_its_downloads(self):
        place.choose("uuid-data")
        os.makedirs(os.path.join(self.kept, "cache"))
        self.assertEqual(place.choose("uuid-data"), "")
        self.assertEqual(os.listdir(self.kept), ["cache"])
        self.assertEqual(place.choose("system"), "")
        self.assertEqual(os.listdir(self.point), [])


class MissingTest(PcCase):
    def setUp(self):
        super().setUp()
        self.point = self.pc.data()
        self.assertEqual(setup.keep_on("uuid-data"), "")

    def gone(self):
        self.pc.unmount(self.point)
        shutil.rmtree(self.point)
        os.makedirs(self.point)

    def test_a_drive_that_is_not_mounted(self):
        self.gone()
        with self.assertRaises(place.Missing) as raised:
            place.require()
        self.assertEqual(problems.kind_of(str(raised.exception)), "drive_missing")
        self.assertIn("nothing is mounted", place.missing())

    def test_another_drive_in_its_place(self):
        with open(self.pc.path("udev", "b8:17"), "w") as f:
            f.write("E:ID_FS_UUID=uuid-other\n")
        self.assertIn("another drive", place.missing())

    def test_its_folder_swapped_for_one_others_can_write(self):
        os.chmod(place.folder(), 0o777)
        self.assertIn("isn't Windows mode's own", place.missing())

    def test_windows_never_starts_without_it(self):
        self.gone()
        with mock.patch.object(virsh, "run") as run, self.assertRaises(place.Missing):
            virsh.start("wildos-windows")
        run.assert_not_called()

    def test_nothing_is_made_in_the_bare_folder(self):
        self.gone()

        class Svc:
            state = {"setup": {"running": True}}
            cfg = {"domain": "wildos-windows"}
            save_state = notify = lambda self: None
        s = setup.Setup(Svc())
        with mock.patch.object(setup, "DRIVE_WAIT", 0), mock.patch.object(setup.virsh, "run") as run, \
                mock.patch.object(setup.subprocess, "run") as ran, mock.patch.object(setup, "log"):
            for step in (s.stages, s.step_media, s.define, lambda: s.prepare_start("wildos-windows")):
                with self.assertRaises((setup.Problem, place.Missing)):
                    step()
            s.attempts()
            run.assert_not_called()
            ran.assert_not_called()
        self.assertEqual(os.listdir(self.point), [])
        self.assertEqual(s.rec["problem"]["text"], place.GONE)
        self.assertTrue(s.rec["running"])

    def test_removing_works_without_the_drive(self):
        self.gone()
        self.assertEqual(setup.keep_on("system"), "")
        self.assertIsNone(place.record())
        self.assertEqual(setup.DISK, os.path.join(self.pc.state, "windows.qcow2"))


class SetupPlaceTest(PcCase):
    def test_setups_paths_follow_the_drive(self):
        point = self.pc.data()
        os.makedirs(setup.CACHE)
        self.assertEqual(setup.keep_on("uuid-data"), "")
        kept = os.path.join(point, "wildos-winmode", "windows")
        self.assertEqual(setup.DISK, os.path.join(kept, "windows.qcow2"))
        self.assertEqual(setup.WINDOWS_ISO, os.path.join(kept, "cache", "windows.iso"))
        # The small drive isn't left holding an earlier try's download.
        self.assertFalse(os.path.exists(os.path.join(self.pc.state, "cache")))
        self.assertEqual(setup.LOG, os.path.join(os.path.dirname(setup.MARKER), "setup.log"))
        setup.make_cache()
        self.assertTrue(os.path.isdir(setup.CACHE))
        self.assertEqual(setup.keep_on(None), "")
        self.assertEqual(setup.DISK, os.path.join(self.pc.state, "windows.qcow2"))
        self.assertEqual(os.listdir(point), [])

    def start(self, **request):
        class Svc:
            state = {}
            cfg = {"domain": "wildos-windows"}
            save_state = notify = lambda self: None
        s = setup.Setup(Svc())
        s.launch = lambda: None
        s.start_existing = lambda request, uid: "existing"
        asked = {"terms": {"windows": True}, "licence": {"source": "none"}, **request}
        with mock.patch.object(setup.virsh, "state", lambda d: ""), mock.patch.object(setup, "cpu_runs", lambda b: True), \
                mock.patch.object(setup, "SECRETS", self.pc.path("secrets")):
            return s.start(asked, 1000)

    def test_the_request_names_a_drive(self):
        point = self.pc.data()
        self.assertEqual(self.start(drive="uuid-data"), "")
        self.assertEqual(place.record()["mount"], point)
        self.assertEqual(self.start(), "")
        self.assertIsNone(place.record())
        self.assertEqual(self.start(drive="/etc"), place.UNKNOWN)

    def test_terms_come_before_anything_is_made(self):
        point = self.pc.data()
        self.assertEqual(self.start(drive="uuid-data", terms={}), "Accept Microsoft's licence terms first.")
        self.assertEqual(os.listdir(point), [])

    def test_the_windows_on_this_pc_never_gets_a_drive(self):
        self.pc.data()
        self.start(drive="uuid-data")
        self.assertEqual(self.start(drive="uuid-data", existing={"partuuid": "x"}), "existing")
        self.assertIsNone(place.record())
        self.assertEqual(setup.CACHE, os.path.join(self.pc.state, "cache"))

    def space(self, free, runtime=True):
        class Svc:
            state = {"setup": {"options": {"memoryGb": 4}}}
            cfg = {"domain": "wildos-windows"}
        usage = lambda path: mock.Mock(free=free["system" if path == self.pc.state else "data"])  # noqa: E731
        with mock.patch.object(setup.shutil, "disk_usage", usage), mock.patch.object(setup, "runtime_installed", lambda: runtime):
            setup.Setup(Svc()).check_space()

    def test_the_space_is_checked_where_windows_goes(self):
        with self.assertRaises(setup.Problem) as raised:
            self.space({"system": 20 * GB, "data": 500 * GB})
        self.assertEqual(raised.exception.text, "Windows mode needs 43.0 GB free and this PC has 20.0 GB.")
        self.pc.data()
        setup.keep_on("uuid-data")
        self.space({"system": 20 * GB, "data": 500 * GB})
        with self.assertRaises(setup.Problem) as raised:
            self.space({"system": 500 * GB, "data": 20 * GB})
        self.assertEqual(raised.exception.text, "Windows mode needs 43.0 GB free on the drive it's kept on, which has 20.0 GB.")

    def test_the_programs_need_room_on_the_system_drive(self):
        self.pc.data()
        setup.keep_on("uuid-data")
        with self.assertRaises(setup.Problem) as raised:
            self.space({"system": GB // 2, "data": 500 * GB}, runtime=False)
        self.assertEqual(raised.exception.kind, "space")
        self.space({"system": GB // 2, "data": 500 * GB}, runtime=True)


class MemoryTest(PcCase):
    """Windows' memory saved beside its disk, through a pretend virsh."""

    def setUp(self):
        super().setUp()
        self.calls = []

        def run(*args, **kw):
            self.calls.append(args)
            if args[0] == "save":
                with open(args[2], "w") as f:
                    f.write("memory")
            return {"domstate": "shut off", "dominfo": "Managed save:   no"}.get(args[0], "")
        self.patch = mock.patch.object(virsh, "run", run)
        self.patch.start()
        self.addCleanup(self.patch.stop)

    def saved(self):
        self.pc.data()
        setup.keep_on("uuid-data")
        with open(setup.DISK, "w") as f:
            f.write("Windows")
        virsh.save("w")
        self.calls.clear()
        return os.path.join(place.folder(), "memory.save")

    def test_the_system_drive_keeps_libvirts_own(self):
        virsh.save("w")
        self.assertEqual(self.calls, [("managedsave", "w", "--running")])
        virsh.start("w")
        self.assertEqual(self.calls[-1], ("start", "w"))
        self.assertEqual(virsh.state("w"), "shut off")

    def test_saved_and_loaded_beside_the_disk(self):
        path = self.saved()
        self.assertEqual(os.stat(path).st_mode & 0o777, 0o600)
        self.assertEqual(virsh.state("w"), "saved")
        virsh.start("w")
        self.assertIn(("restore", path), self.calls)
        self.assertNotIn(("start", "w"), self.calls)
        self.assertFalse(os.path.exists(path))
        self.assertEqual(virsh.state("w"), "shut off")

    def test_never_loaded_on_a_disk_used_since(self):
        path = self.saved()
        with open(setup.DISK, "a") as f:
            f.write(" ran without it")
        self.assertEqual(virsh.state("w"), "shut off")
        virsh.start("w")
        self.assertEqual(self.calls[-1], ("start", "w"))
        self.assertFalse(os.path.exists(path))

    def test_half_a_save_does_not_count(self):
        path = self.saved()
        os.remove(path + ".json")
        self.assertEqual(virsh.state("w"), "shut off")

    def test_one_that_will_not_load_can_be_dropped(self):
        path = self.saved()
        virsh.drop_saved("w")
        self.assertFalse(os.path.exists(path))
        self.assertEqual(virsh.state("w"), "shut off")


if __name__ == "__main__":
    unittest.main()
