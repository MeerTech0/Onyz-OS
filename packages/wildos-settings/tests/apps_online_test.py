#!/usr/bin/python3
"""What settings-apps-online keeps, writes for OpenSnitch and lists, against
files of its own. Runs without root and starts nothing.

    python3 -I apps_online_test.py
"""

import contextlib
import importlib.machinery
import importlib.util
import io
import json
import os
import re
import sys
import tempfile
import unittest

HELPER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "settings-apps-online")
CURL = ("program", "/usr/bin/curl")


def load():
    sys.dont_write_bytecode = True
    loader = importlib.machinery.SourceFileLoader("settings_apps_online", HELPER)
    module = importlib.util.module_from_spec(importlib.util.spec_from_loader("settings_apps_online", loader))
    loader.exec_module(module)
    return module


def event(path="/usr/bin/curl", uid=1000, ip="203.0.113.7", host="www.example.com", args=None, env=None, action="allow"):
    return {"Event": {"user_id": uid, "process_path": path, "process_args": args or [path], "process_env": env or {}, "process_id": 0,
                      "src_ip": "192.168.1.5", "dst_ip": ip, "dst_host": host}, "Action": action}


class Base(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.m = m = load()
        for name in ("CONFIG", "RULES", "KEEP", "RUN", "LOCK"):
            setattr(m, name, os.path.join(self.dir.name, name.lower()))
        self.calls, self.closed = [], []
        m.systemctl = lambda *a: self.calls.append(a) or True
        m.installed = lambda p: p in self.packages
        m.close_connections = lambda apps=(), where=None: self.closed.append(where or set(apps))
        m.clear_tables = lambda: None
        m.apt_install = self.install
        m.remove_packages = lambda: self.packages.clear()
        m.DAEMON = os.path.join(self.dir.name, "opensnitchd")
        m.os.makedirs(self.dir.name, exist_ok=True)
        self.packages, self.problem = set(), ""

    def tearDown(self):
        self.dir.cleanup()

    def install(self, packages):
        if not self.problem:
            self.packages.update(packages)
            open(self.m.DAEMON, "w").close()
        return self.problem

    def ask(self, *args):
        argv, sys.argv = sys.argv, ["settings-apps-online", *args]
        said, self.code = io.StringIO(), 0
        real, self.m.os.makedirs = self.m.os.makedirs, lambda p, *a, **k: None if p == "/run/wildos" else real(p, *a, **k)
        try:
            with contextlib.redirect_stderr(said), contextlib.redirect_stdout(io.StringIO()):
                self.m.main()
        except SystemExit as e:
            self.code = e.code
        finally:
            sys.argv, self.m.os.makedirs = argv, real
        return said.getvalue()

    def config(self):
        return self.m.read_json(self.m.CONFIG, {})

    def rules(self):
        out = {}
        for name in sorted(os.listdir(self.m.RULES)) if os.path.isdir(self.m.RULES) else ():
            with open(os.path.join(self.m.RULES, name), encoding="utf-8") as f:
                out[name[:-5]] = json.load(f)
        return out


class Choices(Base):
    def test_on_and_off(self):
        self.ask("on")
        self.assertEqual(self.code, 0)
        self.assertTrue(self.config()["on"] and self.config()["installed"])
        self.assertEqual(list(self.rules()), ["000-system", "001-needed", "900-everything"])
        self.assertIn(("mask", "opensnitch.service"), self.calls)
        os.makedirs(self.m.KEEP, exist_ok=True)
        open(os.path.join(self.m.KEEP, "user-1000.json"), "w").close()
        self.ask("block", *CURL)
        self.ask("off")
        self.assertEqual((self.config()["on"], self.packages, self.rules()), (False, set(), {}))
        self.assertEqual(os.listdir(self.m.KEEP), [])
        self.assertIn("program:/usr/bin/curl", self.config()["apps"])

    def test_someone_elses_opensnitch_is_left_alone(self):
        self.packages.add("opensnitch")
        self.assertIn("already installed", self.ask("on"))
        self.assertEqual((self.config(), self.packages), ({}, {"opensnitch"}))

    def test_a_failed_install_leaves_nothing(self):
        self.problem = "No room."
        self.assertIn("No room.", self.ask("on"))
        self.assertEqual((self.config()["on"], self.config()["installed"], self.rules()), (False, False, {}))

    def test_a_service_that_will_not_start_is_taken_out(self):
        self.m.systemctl = lambda *a: a[0] != "start"
        self.assertIn("off again", self.ask("on"))
        self.assertEqual((self.config()["on"], self.packages), (False, set()))

    def test_blocking(self):
        self.ask("on")
        self.ask("block", *CURL, "flatpak", "org.example.App")
        blocks = [r for n, r in self.rules().items() if n.startswith("100-")]
        self.assertEqual(sorted(r["operator"]["data"] for r in blocks), ["/usr/bin/curl", "org.example.App"])
        self.assertTrue(all(r["action"] == "reject" for r in blocks))
        self.assertEqual(self.closed, [{CURL, ("flatpak", "org.example.App")}])
        self.ask("allow", *CURL, "flatpak", "org.example.App")
        self.assertEqual(len(self.rules()), 3)

    def test_what_wild_os_needs_cannot_be_blocked(self):
        self.ask("on")
        for path in ("/usr/bin/wildos-settings", "/usr/libexec/wildos/anything", "/usr/bin/flatpak"):
            self.assertIn("can't be blocked", self.ask("block", *CURL, "program", path))
        self.assertEqual(self.config()["apps"], {})
        with open(self.m.CONFIG, "w", encoding="utf-8") as f:
            json.dump({"on": True, "apps": {"program:/usr/bin/flatpak": True}}, f)
        self.assertEqual(self.m.load_config()["apps"], {})

    def test_addresses(self):
        for asked, kept in (("Example.COM.", "example.com"), ("2001:DB8::1", "2001:db8::1"), ("münchen.de", "xn--mnchen-3ya.de")):
            self.ask("block-address", asked)
            self.assertEqual(self.config()["addresses"], [kept])
            self.ask("allow-address", kept)
        for asked in ("127.0.0.1", "nonsense", "a b.com", "../x.com", ""):
            self.ask("block-address", asked)
            self.assertNotEqual(self.code, 0)

    def test_clearing_needs_somebody_to_ask(self):
        asked = []
        self.m.ask_service = lambda what: asked.append(what) or True
        self.ask("clear")
        self.assertNotEqual(self.code, 0)
        os.environ["PKEXEC_UID"] = "1000"
        try:
            self.ask("clear")
        finally:
            del os.environ["PKEXEC_UID"]
        self.assertEqual((self.code, asked), (0, [b"clear 1000"]))

    def test_refuses_anything_else(self):
        for args in ((), ("on", "now"), ("block",), ("block", "program"), ("block", "program", "relative"), ("block", "program", "/a/../b"),
                     ("block", "flatpak", "../x"), ("block", "other", "/x"), ("block", *CURL, "program")):
            self.ask(*args)
            self.assertNotEqual(self.code, 0, args)
        os.environ["PKEXEC_UID"] = "1000"
        try:
            self.ask("watch")
            self.assertNotEqual(self.code, 0)
        finally:
            del os.environ["PKEXEC_UID"]


class Rules(Base):
    def test_an_address_and_everything_under_it(self):
        rx = re.compile(self.m.address_operator("example.com")["data"])
        for name in ("example.com", "news.example.com", "example.com."):
            self.assertTrue(rx.search(name), name)
        for name in ("notexample.com", "example.com.evil.net", "exampleXcom", ""):
            self.assertFalse(rx.search(name), name)

    def test_system_accounts(self):
        rx = re.compile(next(r for r in self.m.rules(self.m.DEFAULT) if r["name"] == "000-system")["operator"]["data"])
        self.assertEqual([u for u in ("0", "101", "998", "1000", "1001", "10000", "59999", "61184", "65534") if rx.search(u)],
                         ["0", "101", "998", "61184", "65534"])

    def test_needed_paths_only_match_whole(self):
        rx = re.compile(next(r for r in self.m.rules(self.m.DEFAULT) if r["name"] == "001-needed")["operator"]["data"])
        self.assertTrue(rx.search("/usr/libexec/wildos/x") and rx.search("/usr/bin/flatpak"))
        self.assertFalse(rx.search("/home/me/usr/bin/flatpak") or rx.search("/usr/bin/flatpak-spawned"))

    def test_scripts_wine_and_appimages(self):
        def hits(kind, ident, path, command):
            op = self.m.app_operator(kind, ident)
            parts = op["list"] or [op]
            value = {"process.path": path, "process.command": command}
            return all(re.search(o["data"], value[o["operand"]], 0 if o["sensitive"] else re.I) for o in parts)
        self.assertTrue(hits("script", "/usr/bin/a.b", "/usr/bin/python3.13", "/usr/bin/python3 -u /usr/bin/a.b --x"))
        self.assertFalse(hits("script", "/usr/bin/a.b", "/usr/bin/python3.13", "/usr/bin/python3 /usr/bin/other /usr/bin/a.b"))
        self.assertFalse(hits("script", "/usr/bin/a.b", "/usr/bin/python3.13", "/usr/bin/python3 /usr/bin/a.bc"))
        self.assertTrue(hits("wine", "Game.exe", "/opt/wine/bin/wine64-preloader", "C:\\Games\\game.exe -x"))
        self.assertFalse(hits("wine", "Game.exe", "/opt/wine/bin/wine64-preloader", "C:\\Games\\othergame.exe"))
        self.assertTrue(hits("appimage", "/home/a/Krita-5.AppImage", "/tmp/.mount_Krita-aB3dE6/usr/bin/krita", ""))
        self.assertFalse(hits("appimage", "/home/a/Krita-5.AppImage", "/tmp/.mount_OtherXaB3dE6/usr/bin/krita", ""))


class Listing(Base):
    def test_what_an_app_is(self):
        who = self.m.identify
        self.assertEqual(who("/app/bin/x", [], {"FLATPAK_ID": "org.example.App"}), ("flatpak", "org.example.App"))
        self.assertEqual(who("/usr/bin/python3.13", ["python3", "-u", "/usr/bin/tool"], {}), ("script", "/usr/bin/tool"))
        self.assertEqual(who("/usr/bin/python3.13", ["python3", "-c", "x"], {}), ("program", "/usr/bin/python3.13"))
        self.assertEqual(who("/tmp/.mount_AppXYZabcdef/app", [], {"APPIMAGE": "/home/a/App.AppImage"}), ("appimage", "/home/a/App.AppImage"))
        self.assertEqual(who("/x/wine64-preloader", ["C:\\a\\Game.exe"], {}), ("wine", "Game.exe"))

    def test_only_people_and_only_elsewhere(self):
        self.assertEqual(self.m.worth_listing(event()), (1000, "program:/usr/bin/curl", "www.example.com", False))
        self.assertEqual(self.m.worth_listing(event(host=""))[2], "203.0.113.7")
        self.assertTrue(self.m.worth_listing(event(action="reject"))[3])
        for e in (event(uid=0), event(uid=998), event(uid=65534), event(ip="127.0.0.1"), event(ip="224.0.0.251"), event(ip="192.168.1.255"),
                  event(path=""), event(path="Kernel connection"), event(ip="x"), {"Event": None}, {}):
            self.assertIsNone(self.m.worth_listing(e))

    def test_kept_small_and_for_thirty_days(self):
        entry = self.m.List(1000)
        for i in range(self.m.MOST_ADDRESSES + 20):
            entry.add("program:/a", "h%d.example.com" % i, 1000 + i, False)
        self.assertEqual(len(entry.apps["program:/a"]["to"]), self.m.MOST_ADDRESSES)
        self.assertNotIn("h0.example.com", entry.apps["program:/a"]["to"])
        for i in range(self.m.MOST_APPS + 20):
            entry.add("program:/b%d" % i, "x.example.com", 5000 + i, False)
        self.assertEqual(len(entry.apps), self.m.MOST_APPS)
        entry.tidy(5010 + self.m.DAYS * 86400)
        self.assertEqual(min(a["last"] for a in entry.apps.values()), 5020)

    def test_saved_for_root_and_read_back(self):
        os.makedirs(self.m.KEEP)
        entry = self.m.List(1000)
        entry.add("program:/usr/bin/flatpak", "x.example.com", 7, True)
        entry.save()
        self.assertEqual(os.stat(entry.kept()).st_mode & 0o777, 0o600)
        self.assertEqual(self.m.List(1000).apps, entry.apps)


if __name__ == "__main__":
    unittest.main()
