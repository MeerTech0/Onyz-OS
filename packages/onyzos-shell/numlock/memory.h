/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@onyz-os.vercel.app>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <QString>

#include <optional>

namespace OnyzOS::NumLockMemory
{

// kcminputrc [Keyboard] NumLock, as Settings > Keyboard writes it.
enum Setting {
    On = 0,
    Off = 1,
    AsItWas = 2,
};

// "on" or "off" in the file, nothing for a missing or unreadable one.
std::optional<bool> read(const QString &path);
bool write(const QString &path, bool on);

// /sys/class/dmi/id/chassis_type's number, for a computer that has never
// had Num Lock remembered.
bool defaultFor(const QString &chassisType);

// What Num Lock is set to as KWin starts; nothing leaves KWin's own choice
// (Settings' On or Off, which KWin applies itself).
std::optional<bool> atStart(int setting, std::optional<bool> remembered, const QString &chassisType);

}
