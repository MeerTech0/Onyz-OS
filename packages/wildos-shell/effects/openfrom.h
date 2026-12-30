/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

namespace WildOS
{

// Window data one of our effects leaves for another: the QRectF on the
// desktop a new window opens out of. wildos_opening knows it (the app's icon
// in the middle of the screen, or what was clicked in Start) and
// wildos_springs moves the window. Without it a window opens out of its
// taskbar button.
constexpr int OpenFromRole = 0x574f4f46;

}
