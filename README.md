<div align="center">

<img alt="Onyz OS Logo" src="branding/logo/wild-os-icon.svg" width="108">

# Onyz OS

### Linux privacy. Windows ease. Created by **Onyz Studio**.

A free, open-source, hardened Linux desktop built on **Debian 13 (Trixie)** and **KDE Plasma 6** — laid out like Windows, designed for speed and privacy, and capable of running your Windows apps when you need them.

**[Releases & ISO Downloads](https://github.com/MeerTech0/Onyz-OS/releases)** · **[Onyz Studio](https://onyz-studio-eight.vercel.app)** · **[Discussions](https://github.com/MeerTech0/Onyz-OS/discussions)**

[![Release](https://img.shields.io/github/v/release/MeerTech0/Onyz-OS?include_prereleases&label=release&style=flat-square)](https://github.com/MeerTech0/Onyz-OS/releases)
[![Licence](https://img.shields.io/badge/licence-GPL--3.0-e2e8f0?style=flat-square)](LICENSE)
[![Debian 13](https://img.shields.io/badge/base-Debian%2013-a80030?style=flat-square)](https://www.debian.org)
[![KDE Plasma](https://img.shields.io/badge/desktop-KDE%20Plasma%206-5a72c8?style=flat-square)](https://kde.org/plasma-desktop/)

</div>

---

## Highlights

- **Familiar Windows-style layout** — Centered or left-aligned taskbar, Start menu with instant search, window snapping, taskbar previews, and familiar shortcuts (`Win+R`, `Ctrl+Shift+Esc`, `Alt+Tab`).
- **Onyz Studio Visual Identity** — Custom faceted liquid-silver emblem, Obsidian Dark default wallpaper, and Pearl Light daylight theme.
- **Privacy & Hardening** — Zero telemetry, no forced cloud account, AppArmor sandboxing, LUKS2 full-disk encryption support, and Secure Boot compatibility.
- **Btrfs Snapshots & Rollback** — Automatic restore points before every update so you can undo changes or recover previous file versions.
- **Windows Mode** — Run a licensed Windows 11 Pro environment seamlessly in the background so Windows apps appear as normal windows beside Linux apps.
- **Built-in Apps** — Files, Store, Office (Word/Excel/PowerPoint compatible), PDF, Mail, Notes, Remote (RDP & SSH), Backup, Games (Steam/Heroic/Lutris/Proton), Capture, Task Manager, and Terminal.

## Download ISO

Download the latest bootable 64-bit ISO (`onyz-os-*-amd64.iso`) and `.sha256` checksum from the **[Releases](https://github.com/MeerTech0/Onyz-OS/releases)** page.

Write to an 8 GB or larger USB flash drive using **Rufus**, **Ventoy**, or **balenaEtcher**.

### System Requirements
- **Architecture:** 64-bit x86_64
- **RAM:** 4 GB minimum (8 GB+ recommended; 16 GB+ for Windows Mode)
- **Storage:** 40 GB+ free disk space
- **USB:** 8 GB or larger

## Build the ISO from Source

### Option 1: GitHub Actions (Cloud)
Run the **`Build Onyz OS ISO`** workflow from the **Actions** tab (or push a version tag such as `v0.1.0-onyz`). It builds the bootable ISO on an Ubuntu runner and attaches it directly to GitHub Releases.

### Option 2: Locally with Docker
On **Linux / macOS**:
```bash
./build-iso.sh
```

On **Windows (PowerShell)** — requires Docker Desktop with WSL 2 backend:
```powershell
.\build-iso.ps1
```

The bootable ISO and `.sha256` checksum are written to `out/`.

## Repository Layout

- `branding/` — Onyz OS logos, icons, and Obsidian Dark / Pearl Light wallpapers
- `build/` — Debian 13 + KDE Plasma live ISO builder, GRUB boot menu, hooks, and patches
- `packages/` — Custom desktop apps, shell, settings, installer, and system integration packages
- `tools/` — Validation and maintenance scripts
- `.github/workflows/build-iso.yml` — Automated cloud ISO builder & release publisher

## Credits & License

**Created by Onyz Studio** (founder Sameer).

Onyz OS is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [LICENSE](LICENSE).
Onyz OS is forked and customized from [Wild OS](https://github.com/wildorigins/wildos) by Wild Origins, preserving all upstream open-source licensing and attributions.
