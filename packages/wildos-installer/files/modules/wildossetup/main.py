#!/usr/bin/env python3
"""Applies the Your setup answers (setup.qml, global storage wildosSetup) to
the new system. Only the browser is downloaded, if the PC is online; the
rest works without, as it may not be until its first start.

- The Onyz OS apps that were not wanted are removed. They are all in the
  image already, so this only takes them out; the packages job that runs
  next follows its own removals with apt autoremove, which also clears what
  only those apps needed.
- With games, 32-bit support is turned on through Settings' own helper, so
  the installed system is in exactly the state the Gaming page would leave.
- A browser other than Brave is installed from its maker, so it is there at
  the first sign-in. Offline or on a slow line it is left for the card.
- Everything else that needs the internet is written to
  /etc/wildos/first-setup.json for the card at the first sign-in
  (docs/installer-setup-contract.md).
"""

import json
import os
import socket
import subprocess

import libcalamares

FIRST_SETUP = "etc/wildos/first-setup.json"
# The office apps share wildos-office, which nothing else needs once all
# three are gone; autoremove would leave it, as wildos-desktop recommends
# them and so keeps their shared part wanted.
OFFICE = {"wildos-write", "wildos-tables", "wildos-slides"}


def pretty_name():
    return "Setting up Onyz OS the way you chose"


def installed(root, packages):
    # With no names dpkg-query lists every package on the system.
    if not packages:
        return []
    r = subprocess.run(["chroot", root, "dpkg-query", "-W", "-f", "${Package} ${Status}\\n"] + packages,
                       capture_output=True, text=True)
    return [line.split()[0] for line in r.stdout.splitlines() if line.endswith(" installed")]


def remove_apps(root, packages):
    packages = [p for p in packages if p.startswith("wildos-")]
    if not packages:
        return None
    if OFFICE <= set(packages):
        packages = packages + ["wildos-office"]
    packages = installed(root, packages)
    if not packages:
        return None
    libcalamares.utils.debug("Your setup: removing " + " ".join(packages))
    env = dict(os.environ, DEBIAN_FRONTEND="noninteractive")
    r = subprocess.run(["chroot", root, "apt-get", "-y", "-q", "purge"] + packages,
                       capture_output=True, text=True, env=env)
    if r.returncode != 0:
        libcalamares.utils.warning(r.stdout + r.stderr)
        return ("The apps you chose not to have could not be removed",
                "Nothing else is affected. You can remove them from the Store after the install.")
    return None


def turn_on_32bit(root):
    # The helper rebuilds the start-up image and the boot menu itself, which
    # the install does anyway a few steps later (finalize-target, bootloader).
    # It skips the image when it sees a live system's folder, so that folder
    # is made in the new system's own /run (a tmpfs) while it runs, saving a
    # minute or two. Its boot menu update fails here, before the boot loader
    # exists, and is not needed: the boot loader step reads the drop-in.
    live = os.path.join(root, "run/initramfs/live")
    made = not os.path.isdir(live)
    if made:
        os.makedirs(live, exist_ok=True)
    try:
        subprocess.run(["chroot", root, "/usr/libexec/wildos/settings-32bit", "on"],
                       capture_output=True, text=True)
    finally:
        if made:
            os.rmdir(live)
    if not os.path.exists(os.path.join(root, "etc/wildos/32bit")):
        return ("32-bit support could not be turned on",
                "Games can still be set up. Turn it on in Settings, Gaming, after the install.")
    return None


BROWSER_HOSTS = {
    "firefox": "packages.mozilla.org",
    "vivaldi": "repo.vivaldi.com",
    "opera": "deb.opera.com",
    "chrome": "dl.google.com",
}
# How long the downloads may hold the install up. What has arrived by then is
# kept, and the first sign-in carries on from it.
BROWSER_LIMIT = 240


def lend_resolver(root):
    """The live system's way of looking up names, for the time the new
    system needs one. Returns what puts it back."""
    path = os.path.join(root, "etc/resolv.conf")
    if os.path.islink(path):
        target = os.readlink(path)
        path = os.path.join(root, target.lstrip("/")) if target.startswith("/") else \
            os.path.normpath(os.path.join(root, "etc", target))
    if os.path.exists(path) and os.path.getsize(path):
        return lambda: None
    made = not os.path.exists(path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open("/etc/resolv.conf") as live, open(path, "w") as f:
        f.write(live.read())

    def back():
        if made:
            os.unlink(path)
        else:
            open(path, "w").close()
    return back


def install_browser(root, name):
    host = BROWSER_HOSTS.get(name)
    if not host:
        return
    try:
        socket.create_connection((host, 443), timeout=5).close()
    except OSError as e:
        libcalamares.utils.debug("Your setup: %s after the first sign-in (%s)" % (name, e))
        return
    back = lend_resolver(root)
    try:
        p = subprocess.Popen(["chroot", root, "/usr/libexec/wildos/settings-browser", "install", name,
                              "--limit", str(BROWSER_LIMIT)],
                             stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        for line in p.stdout:
            words = line.split()
            if words[:1] == ["progress"]:
                libcalamares.job.setprogress(int(words[1]) / 100)
            else:
                libcalamares.utils.debug("Your setup: %s: %s" % (name, line.strip()))
        p.wait()
    finally:
        back()


def run():
    # The page stores its answers as JSON too: a nested map reaches Python
    # jobs empty.
    try:
        setup = json.loads(libcalamares.globalstorage.value("wildosSetupJson") or "{}")
    except ValueError:
        setup = {}
    root = libcalamares.globalstorage.value("rootMountPoint")
    if not root:
        return ("No new system to set up", "The disk was not prepared.")

    problem = remove_apps(root, list(setup.get("removeApps") or []))
    if setup.get("games"):
        problem = turn_on_32bit(root) or problem

    first = setup.get("firstSetup")
    if first:
        try:
            install_browser(root, first.get("browser"))
        except (OSError, ValueError) as e:
            # The card at the first sign-in does it instead.
            libcalamares.utils.warning("Your setup: the browser: %s" % e)
        path = os.path.join(root, FIRST_SETUP)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            json.dump(first, f, indent=2)
            f.write("\n")
        os.chmod(path, 0o644)

    # A problem here is worth saying, not worth failing a whole install for:
    # each part can be done again in Settings or the Store.
    if problem:
        libcalamares.utils.warning("%s: %s" % problem)
    return None
