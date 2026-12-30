#!/usr/bin/python3
"""The mobile hotspot of wildos-network, against a NetworkManager that is
only its D-Bus side, with made-up Wi-Fi cards.

For a throwaway container, as root, with NET_ADMIN and no network of its
own, and the wildos-settings package installed: it uses /etc/wildos, the
system bus and nftables there.

    python3 hotspot_service_test.py [OUTDIR]

The kill switch's rules are left in OUTDIR for firewall_hotspot_test.py.
"""

import json
import os
import subprocess
import sys
import time

NM = "org.freedesktop.NetworkManager"
ROOT = "/org/freedesktop/NetworkManager"
UUID = "b1f3c0de-5a4e-4b8b-9d63-6f2a7c0e4d11"
BIN = "/usr/local/sbin"

PHY = """Wiphy phy0
	Band 1:
		Frequencies:
			* 2412.0 MHz [1] (22.0 dBm)
			* 2437.0 MHz [6] (22.0 dBm)
	Band 2:
		Frequencies:
			* 5180.0 MHz [36] (22.0 dBm)
			* 5260.0 MHz [52] (22.0 dBm) (no IR, radar detection)
	Supported interface modes:
		 * managed
%s"""
CARDS = {
    "alongside": PHY % "\t\t * AP\n\tvalid interface combinations:\n\t\t * #{ managed, AP } <= 2,\n\t\t   total <= 2, #channels <= 1\n",
    "either": PHY % "\t\t * AP\n\tinterface combinations are not supported\n",
    "none": PHY % "\tinterface combinations are not supported\n",
}


def serve():
    import dbus
    import dbus.mainloop.glib
    import dbus.service
    from gi.repository import GLib

    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SystemBus()
    path = dbus.ObjectPath

    class Thing(dbus.service.Object):
        """Any object, with the properties its function gives."""

        def __init__(self, where, props):
            self.props = props
            super().__init__(bus, where)

        @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="s", out_signature="a{sv}")
        def GetAll(self, interface):
            return dbus.Dictionary(self.props(interface), signature="sv")

        @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ss", out_signature="v")
        def Get(self, interface, name):
            return self.props(interface)[name]

        @dbus.service.signal("org.freedesktop.DBus.Properties", signature="sa{sv}as")
        def PropertiesChanged(self, interface, changed, gone):
            pass

        @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ssv")
        def Set(self, interface, name, value):
            self.log.append(["set", str(name), bool(value)])
            GLib.timeout_add(600, self.turn, bool(value))

        def turn(self, on):
            manager.wifi = on
            manager.PropertiesChanged(NM, {}, [])
            return False

    class Device(Thing):
        @dbus.service.signal(NM + ".Device", signature="uuu")
        def StateChanged(self, new, old, reason):
            pass

    class Active(Thing):
        @dbus.service.signal(NM + ".Connection.Active", signature="uu")
        def StateChanged(self, state, reason):
            pass

    class Connection(Thing):
        @dbus.service.method(NM + ".Settings.Connection", out_signature="a{sa{sv}}")
        def GetSettings(self):
            return self.settings

    class Manager(Thing):
        def __init__(self):
            self.wifi, self.hardware, self.fail, self.number = True, True, False, 0
            self.devices, self.active, self.log, self.things = {}, {}, [], []
            super().__init__(ROOT, self.manager)

        def manager(self, _):
            return {"Devices": dbus.Array([path(d["path"]) for d in self.devices.values()], signature="o"),
                    "ActiveConnections": dbus.Array([path(p) for p in self.active], signature="o"),
                    "PrimaryConnection": path("/"), "WirelessEnabled": self.wifi, "WirelessHardwareEnabled": self.hardware, "Connectivity": dbus.UInt32(4)}

        def add_device(self, name, kind, freq=0):
            where = "%s/Devices/%s" % (ROOT, name.replace("-", "_"))
            d = {"path": where, "name": name, "type": kind, "state": 30, "active": "/", "gateway": "", "freq": freq}
            self.devices[name] = d

            def props(interface):
                if interface.endswith("Wireless"):
                    return {"ActiveAccessPoint": path(where + "/ap" if d["freq"] else "/")}
                return {"Interface": name, "DeviceType": dbus.UInt32(kind), "State": dbus.UInt32(d["state"]), "Managed": True, "Driver": "fake",
                        "ActiveConnection": path(d["active"]), "Ip4Config": path(where + "/ip4" if d["state"] == 100 else "/"), "Ip6Config": path("/"),
                        "Ip6Connectivity": dbus.UInt32(0)}
            d["object"] = Device(where, props)
            address = [dbus.Dictionary({"address": "192.0.2.2", "prefix": dbus.UInt32(24)}, signature="sv")]
            self.things += [Thing(where + "/ip4", lambda i: {"Gateway": d["gateway"], "AddressData": dbus.Array(address, signature="a{sv}")}),
                            Thing(where + "/ap", lambda i: {"Frequency": dbus.UInt32(d["freq"])})]

        def state(self, name, state):
            d = self.devices[name]
            old, d["state"] = d["state"], state
            d["object"].StateChanged(state, old, 0)
            self.PropertiesChanged(NM, {"ActiveConnections": self.manager("")["ActiveConnections"]}, [])

        def activate(self, name, settings, then):
            self.number += 1
            where = "%s/ActiveConnection/%d" % (ROOT, self.number)
            con = Connection("%s/Settings/%d" % (ROOT, self.number), lambda i: {"Flags": dbus.UInt32(0)})
            con.settings = settings
            a = {"state": 1, "device": name, "settings": settings, "connection": "%s/Settings/%d" % (ROOT, self.number)}
            about = settings["connection"]
            a["object"] = Active(where, lambda i: {"Id": about["id"], "Uuid": about["uuid"], "State": dbus.UInt32(a["state"]),
                                                   "Connection": path(a["connection"])} if where in self.active else {})
            self.active[where] = a
            self.devices[name]["active"] = where
            self.state(name, 40)
            self.keep = getattr(self, "keep", []) + [con]
            if then:
                GLib.timeout_add(300, self.finish, where, then)
            return a["connection"], where

        def finish(self, where, state):
            a = self.active.get(where)
            if not a or a["state"] == 4:
                return False
            a["state"] = state
            name = a["device"]
            if state == 2:
                self.state(name, 100)
                a["object"].StateChanged(2, 1)
            else:
                self.down(where, 9)
            return False

        def down(self, where, reason):
            a = self.active.pop(where)
            a["state"] = 4
            self.devices[a["device"]]["active"] = "/"
            self.state(a["device"], 30)
            a["object"].StateChanged(4, reason)

        @dbus.service.method(NM, in_signature="s", out_signature="o")
        def GetDeviceByIpIface(self, name):
            if name not in self.devices:
                raise dbus.DBusException("no", name=NM + ".UnknownDevice")
            return self.devices[name]["path"]

        @dbus.service.method(NM, in_signature="a{sa{sv}}ooa{sv}", out_signature="ooa{sv}")
        def AddAndActivateConnection2(self, settings, device, specific, options):
            name = [n for n, d in self.devices.items() if d["path"] == device][0]
            for where in [w for w, a in self.active.items() if a["device"] == name]:
                self.down(where, 0)
            wifi = settings["802-11-wireless"]
            self.log.append(["up", name, {"ssid": bytes(wifi["ssid"]).decode(), "mode": wifi["mode"], "band": wifi["band"], "channel": int(wifi.get("channel", 0)),
                                          "security": {k: v for k, v in settings["802-11-wireless-security"].items()},
                                          "ipv4": settings["ipv4"]["method"], "ipv6": settings["ipv6"]["method"],
                                          "autoconnect": bool(settings["connection"]["autoconnect"]), "uuid": settings["connection"]["uuid"]}, dict(options)])
            con, active = self.activate(name, settings, 4 if self.fail else 2)
            return path(con), path(active), {}

        @dbus.service.method(NM, in_signature="ooo", out_signature="o")
        def ActivateConnection(self, connection, device, specific):
            self.log.append(["rejoin", str(connection), str(device)])
            return path("/")

        @dbus.service.method(NM, in_signature="o")
        def DeactivateConnection(self, where):
            self.log.append(["down", self.active[where]["device"]])
            GLib.timeout_add(200, self.down, str(where), 2)

        @dbus.service.method("test.Mock", in_signature="s", out_signature="s")
        def Do(self, text):
            what, *args = json.loads(text)
            if what == "log":
                out, self.log = self.log, []
                return json.dumps(out)
            if what == "device":
                self.add_device(*args)
            elif what == "remove":
                self.devices.pop(args[0], None)
            elif what == "connect":
                name, title, kind, gateway, freq = args
                self.devices[name].update(gateway=gateway, freq=freq)
                where = self.activate(name, dbus.Dictionary({"connection": dbus.Dictionary({"id": title, "uuid": title.lower() * 4, "type": kind}, signature="sv"),
                                                             "ipv4": dbus.Dictionary({"method": "auto"}, signature="sv")}, signature="sa{sv}"), 0)[1]
                self.finish(where, 2)
            elif what == "disconnect":
                for where in [w for w, a in self.active.items() if a["device"] == args[0]]:
                    self.down(where, 0)
                self.devices[args[0]].update(gateway="", freq=0)
            elif what == "set":
                setattr(self, args[0], args[1])
                self.PropertiesChanged(NM, {}, [])
            elif what == "nmcli":
                fields = args[args.index("-f") + 1].split(",") if "-f" in args else []
                if "ipv4.method" in args:
                    return next((a["settings"]["ipv4"]["method"] for a in self.active.values() if a["settings"]["connection"]["uuid"] == args[-1]), "")
                rows = []
                for where, a in self.active.items():
                    c = a["settings"]["connection"]
                    row = {"UUID": c["uuid"], "NAME": c["id"], "TYPE": c["type"], "DEVICE": a["device"], "STATE": {1: "activating", 2: "activated"}.get(a["state"], ""),
                           "ACTIVE-PATH": where, "FILENAME": "/run/x", "DBUS-PATH": a["connection"]}
                    rows.append(":".join(str(row[f]).replace(":", "\\:") for f in fields))
                return "\n".join(rows)
            return ""

    class Polkit(dbus.service.Object):
        @dbus.service.method("org.freedesktop.PolicyKit1.Authority", in_signature="(sa{sv})sa{ss}us", out_signature="(bba{ss})", sender_keyword="sender")
        def CheckAuthorization(self, subject, action, details, flags, cancel, sender=None):
            uid = bus.get_unix_user(subject[1]["name"])
            manager.log.append(["polkit", str(action), int(uid), int(flags)])
            return (uid == 1000, False, dbus.Dictionary({}, signature="ss"))

        @dbus.service.signal("org.freedesktop.PolicyKit1.Authority")
        def Changed(self):
            pass

        @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="s", out_signature="a{sv}")
        def GetAll(self, interface):
            return {"BackendName": "test", "BackendVersion": "1", "BackendFeatures": dbus.UInt32(0)}

    manager = Manager()
    names = [dbus.service.BusName(n, bus) for n in (NM, "org.freedesktop.PolicyKit1", "org.freedesktop.hostname1")]
    Polkit(bus, "/org/freedesktop/PolicyKit1/Authority")
    Thing("/org/freedesktop/hostname1", lambda i: {"PrettyHostname": "Sam's PC", "Hostname": "pc"})
    assert names
    GLib.MainLoop().run()


def tool(name, args):
    """The commands wildos-network runs, answered from the made-up cards."""
    with open("/tmp/tools.log", "a", encoding="utf-8") as f:
        f.write(" ".join([name] + args) + "\n")
    if name == "nmcli":
        print(do("nmcli", *args))
    elif name == "sysctl":
        if args[0] == "-n":
            print(open("/tmp/forward", encoding="utf-8").read())
    elif name == "iw":
        if args[-1] == "info" and args[0] == "dev":
            print("Interface %s\n\twiphy 0" % args[1])
        elif args[-1] == "info":
            print(CARDS[open("/tmp/card", encoding="utf-8").read()])
        elif "add" in args:
            subprocess.run(["ip", "link", "add", args[4], "type", "dummy"], check=True)
            do("device", args[4], 2)
        elif "del" in args:
            subprocess.run(["ip", "link", "del", args[1]], check=True)
            do("remove", args[1])
        elif "dump" in args:
            print("".join("Station 02:00:00:00:00:%02x (on x)\n\trx bytes: 1\n" % i for i in range(int(open("/tmp/stations", encoding="utf-8").read()))))
    return 0


def do(*what):
    p = subprocess.run(["busctl", "--system", "-j", "call", NM, ROOT, "test.Mock", "Do", "s", json.dumps(what)], capture_output=True, text=True)
    if p.returncode:
        sys.exit("%s: %s" % (what, p.stderr))
    return json.loads(p.stdout)["data"][0]


def ask(method, *args, uid=1000):
    p = subprocess.run(["setpriv", "--reuid", str(uid), "--clear-groups", "busctl", "--system", "-j", "call", "org.wildos.Network", "/org/wildos/Hotspot",
                        "org.wildos.Hotspot", method, *args], capture_output=True, text=True)
    if p.returncode:
        return "error: " + p.stderr.strip()
    return (json.loads(p.stdout).get("data") or [""])[0] if p.stdout.strip() else ""


def status():
    return json.loads(ask("Status"))


failures = 0


def expect(what, got, wanted):
    global failures
    good = wanted(got) if callable(wanted) else got == wanted
    failures += not good
    print("%-4s %s%s" % ("ok" if good else "FAIL", what, "" if good else "  (%r)" % (got,)), flush=True)


def wait(state, limit=8):
    end = time.time() + limit
    while time.time() < end:
        s = status()
        if s["state"] == state:
            return s
        time.sleep(0.1)
    return s


def put(name, text):
    with open("/tmp/" + name, "w", encoding="utf-8") as f:
        f.write(str(text))


def ups():
    return [entry for entry in json.loads(do("log")) if entry[0] != "polkit"]


def table(name):
    return subprocess.run(["nft", "list", "table", "inet", name], capture_output=True, text=True).stdout


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "/tmp"
    me = os.path.abspath(__file__)
    for name in ("iw", "nmcli", "sysctl"):
        with open("%s/%s" % (BIN, name), "w", encoding="utf-8") as f:
            f.write("#!/bin/sh\nexec python3 %s --tool %s \"$@\"\n" % (me, name))
        os.chmod("%s/%s" % (BIN, name), 0o755)
    with open("%s/systemctl" % BIN, "w", encoding="utf-8") as f:
        f.write("#!/bin/sh\nexit 0\n")
    os.chmod("%s/systemctl" % BIN, 0o755)
    os.environ["PATH"] = BIN + ":" + os.environ["PATH"]
    with open("/etc/dbus-1/system.d/test.conf", "w", encoding="utf-8") as f:
        f.write('<busconfig><policy user="root"><allow own="*"/><allow send_type="method_call"/></policy></busconfig>')
    put("forward", "0")
    put("card", "alongside")
    put("stations", "0")
    os.makedirs("/run/dbus", exist_ok=True)
    subprocess.run(["dbus-daemon", "--system", "--fork"], check=True)
    mock = subprocess.Popen([sys.executable, me, "--serve"])
    time.sleep(1.5)
    for name in ("eth0", "wlan0"):
        subprocess.run(["ip", "link", "add", name, "type", "dummy"], check=True)
        subprocess.run(["ip", "link", "set", name, "up"], check=True)
    do("device", "eth0", 1)
    do("device", "wlan0", 2)
    log = open(os.path.join(out, "service.log"), "w", encoding="utf-8")
    service = [subprocess.Popen(["/usr/libexec/wildos/wildos-network"], stderr=log)]
    time.sleep(2)
    try:
        scenarios(service, out, log)
    finally:
        service[0].kill()
        mock.kill()
    print("%d failed" % failures)
    return 1 if failures else 0


def scenarios(service, out, log):
    print("Asking")
    s = status()
    expect("off, and a card can do it", (s["state"], s["available"]), ("off", True))
    expect("nothing to share yet", s["reason"], "no-internet")
    expect("named after the PC", s["name"], "Sam's PC")
    expect("anyone's status holds no password", "password" in s, False)
    password = ask("Password")
    expect("a password of its own", len(password), 14)
    expect("kept, for root only", (json.load(open("/etc/wildos/hotspot.json", encoding="utf-8"))["password"], oct(os.stat("/etc/wildos/hotspot.json").st_mode)[-3:]), (password, "600"))
    expect("not for someone who isn't at the screen", ask("Password", uid=1001), lambda a: a.startswith("error"))
    expect("who can't turn it on either", ask("Start", "b", "true", uid=1001), lambda a: "Access denied" in a)
    asked = [e for e in json.loads(do("log")) if e[0] == "polkit"]
    expect("NetworkManager's own rule decides, with no password window", asked[0][1:2] + [asked[0][3]], ["org.freedesktop.NetworkManager.wifi.share.protected", 0])
    expect("refused with nothing to share", ask("Start", "b", "false"), lambda a: "no-internet" in a)
    expect("an open or short password is refused", ask("Configure", "a{sv}", "1", "password", "s", "short"), lambda a: a.startswith("error"))
    expect("a name too long is refused", ask("Configure", "a{sv}", "1", "name", "s", "x" * 33), lambda a: a.startswith("error"))

    print("Internet from a cable")
    do("connect", "eth0", "Cable", "802-3-ethernet", "192.0.2.1", 0)
    s = status()
    expect("ready", (s["reason"], s["leaves"], s["beside"], s["source"], s["bands"]), ("", "", False, "Cable", ["bg", "a"]))
    ask("Start", "b", "false")
    s = wait("on")
    expect("on", (s["state"], s["clients"]), ("on", 0))
    entry = ups()
    expect("NetworkManager was asked once, on the card itself", [e[:2] for e in entry], [["up", "wlan0"]])
    c, options = entry[0][2], entry[0][3]
    expect("an access point that shares", (c["mode"], c["ipv4"], c["ipv6"], c["ssid"], c["band"]), ("ap", "shared", "disabled", "Sam's PC", "bg"))
    expect("with WPA2 and AES only", c["security"], {"key-mgmt": "wpa-psk", "psk": password, "proto": ["rsn"], "pairwise": ["ccmp"], "group": ["ccmp"]})
    expect("never by itself, and only in memory", (c["autoconnect"], options), (False, {"persist": "volatile"}))
    time.sleep(1.5)
    rules = table("wildos_protection")
    expect("the firewall lets in DHCP and DNS on it and no more", 'iifname "wlan0" udp dport { 53, 67 } accept' in rules and "chain forward" in rules, True)
    put("stations", 2)
    time.sleep(11)
    expect("counts who is connected", status()["clients"], 2)
    ask("Configure", "a{sv}", "2", "name", "s", "Kitchen", "band", "s", "a")
    time.sleep(1)
    s = wait("on")
    expect("starts again with a new name and band", [e[2]["ssid"] + " " + e[2]["band"] + " %d" % e[2]["channel"] for e in ups() if e[0] == "up"], ["Kitchen a 36"])
    ask("Stop")
    s = wait("off")
    expect("off when asked, with no excuse", (s["state"], s["ended"]), ("off", ""))
    time.sleep(1.5)
    rules = table("wildos_protection")
    expect("and the firewall is shut again", "wlan0" in rules or "chain forward" in rules, False)
    expect("passing traffic on goes back to off", "sysctl -q -w net.ipv4.ip_forward=0" in open("/tmp/tools.log", encoding="utf-8").read(), True)
    ask("Configure", "a{sv}", "1", "band", "s", "auto")

    print("Sharing the Wi-Fi network it is on, with a card that can do both")
    do("disconnect", "eth0")
    do("connect", "wlan0", "Home", "802-11-wireless", "192.0.2.1", 5180)
    s = status()
    expect("it stays on the network", (s["reason"], s["leaves"], s["beside"], s["follows"], s["source"]), ("", "", True, True, "Home"))
    ups()
    ask("Start", "b", "false")
    s = wait("on")
    e = ups()
    expect("on an interface of its own, on the network's channel", [(x[0], x[1], x[2]["band"], x[2]["channel"]) for x in e], [("up", "wildos-ap", "a", 36)])
    expect("Home is still up", "wlan0" in do("nmcli", "-f", "DEVICE", "x"), True)
    service[0].kill()
    service[0].wait()
    service[0] = subprocess.Popen(["/usr/libexec/wildos/wildos-network"], stderr=log)
    time.sleep(2)
    expect("still on after an update of this service", status()["state"], "on")
    ask("Stop")
    wait("off")
    expect("the extra interface goes with it", os.path.exists("/sys/class/net/wildos-ap"), False)

    print("With a card that can't")
    put("card", "either")
    s = status()
    expect("refused, and why", (s["reason"], ask("Start", "b", "true")), lambda a: a[0] == "own-wifi" and "own-wifi" in a[1])
    do("connect", "eth0", "Cable", "802-3-ethernet", "192.0.2.1", 0)
    s = status()
    expect("with a cable it says which network it would leave", (s["reason"], s["leaves"], s["source"]), ("", "Home", "Cable"))
    ups()
    expect("and doesn't until told to", ask("Start", "b", "false"), lambda a: "leaves" in a)
    expect("so Home was left alone", ups(), [])
    ask("Start", "b", "true")
    wait("on")
    ask("Stop")
    wait("off")
    time.sleep(0.3)
    expect("Home is joined again afterwards", [x[0] for x in ups()], ["up", "down", "rejoin"])

    print("When it goes wrong")
    do("disconnect", "wlan0")
    do("set", "fail", True)
    ask("Start", "b", "false")
    time.sleep(1.5)
    s = wait("off")
    expect("says it didn't start", (s["state"], s["ended"]), ("off", "failed"))
    do("set", "fail", False)
    ask("Start", "b", "false")
    wait("on")
    do("disconnect", "wlan0")
    s = wait("off")
    expect("taken down by something else", (s["state"], s["ended"]), ("off", "stopped"))
    heard = open("/tmp/heard", "w+", encoding="utf-8")
    listener = subprocess.Popen(["setpriv", "--reuid", "1000", "--clear-groups", "gdbus", "monitor", "--system", "-d", "org.wildos.Network"], stdout=heard)
    time.sleep(1)
    do("disconnect", "eth0")
    do("set", "wifi", False)
    time.sleep(1.5)
    listener.kill()
    expect("Wi-Fi off, told without being asked", "wifi-off" in open("/tmp/heard", encoding="utf-8").read(), True)
    ups()
    expect("with no other internet it stays the person's to turn on", "wifi-off" in ask("Start", "b", "false"), True)
    do("connect", "eth0", "Cable", "802-3-ethernet", "192.0.2.1", 0)
    time.sleep(1)
    expect("with a cable it can be turned on", (status()["available"], status()["reason"]), (True, ""))
    do("set", "hardware", False)
    expect("but not past a switch on the PC", status()["reason"], "wifi-off")
    do("set", "hardware", True)
    ask("Start", "b", "false")
    expect("starting while Wi-Fi comes on", status()["state"], "starting")
    wait("on")
    did = ups()
    expect("Wi-Fi first, then the hotspot", [x[0] for x in did], ["set", "up"])
    ask("Stop")
    wait("off")
    do("set", "wifi", True)
    put("card", "none")
    expect("a card that can't make one", (status()["available"], status()["reason"]), (False, "no-ap"))
    put("card", "alongside")

    print("The kill switch")
    subprocess.run(["ip", "link", "add", "wg0", "type", "dummy"], check=True)
    do("device", "wg0", 29)
    do("connect", "wg0", "Tunnel", "wireguard", "", 0)
    open("/etc/wildos/vpn-kill-switch", "w", encoding="utf-8").close()
    time.sleep(1)
    ask("Start", "b", "false")
    wait("on")
    time.sleep(1)
    rules = table("wildos_kill_switch")
    expect("covers the hotspot", 'iifname "wlan0" oifname "wg0" accept' in rules and 'iifname "wlan0" reject' in rules, True)
    with open(os.path.join(out, "killswitch.nft"), "w", encoding="utf-8") as f:
        f.write(rules)

    print("Nobody connected (a minute's wait)")
    put("stations", 0)
    ask("Configure", "a{sv}", "1", "idle", "i", "1")
    time.sleep(50)
    expect("still on before the time is up", status()["state"], "on")
    s = wait("off", 40)
    expect("then off by itself", (s["state"], s["ended"]), ("off", "idle"))


if __name__ == "__main__":
    if sys.argv[1:] == ["--serve"]:
        serve()
    elif sys.argv[1:2] == ["--tool"]:
        sys.exit(tool(sys.argv[2], sys.argv[3:]))
    else:
        sys.exit(main())
