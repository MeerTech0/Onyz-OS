#!/usr/bin/env python3
"""Builds the GTK 2 half of the Onyz OS GTK theme, WildOS/gtk-2.0.

    python3 generate-gtk2.py

GTK 2 draws its controls from pictures, which can't take their colours from
the scheme as GTK 3 and 4 do. These are Breeze GTK's (LGPL-2.1+, from the
breeze-gtk-theme package, which has to be installed to run this), moved to
the WildOS and WildOSLight schemes. The output is committed, so the package
build does not run this; it needs Pillow.

GTK 2 has no dark preference either, and KDE only swaps themes for it when
the theme is Breeze. libexec/gtk2-theme does that for this one.
"""

import re
import shutil
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
OUT = HERE / "WildOS" / "gtk-2.0"
THEMES = Path("/usr/share/themes")

ACCENT = "3daee9"
# Breeze's greys and where each goes, darkest first, then the accent. Greys
# in between, from soft edges, land in between.
LOOKS = {
    "dark": {
        "from": "Breeze-Dark",
        "greys": [("000000", "000000"), ("141618", "14151b"), ("202326", "181a22"), ("292c30", "262830"),
                  ("57595b", "43454e"), ("fcfcfc", "ffffff"), ("ffffff", "ffffff")],
        "accent": "8fb4ff",
        "scheme": {
            "text_color": "ffffff", "base_color": "14151b", "insensitive_base_color": "16181f",
            "fg_color": "ffffff", "bg_color": "181a22", "selected_fg_color": "0f1530",
            "selected_bg_color": "8fb4ff", "button_fg_color": "ffffff", "tooltip_fg_color": "ffffff",
            "tooltip_bg_color": "232529", "insensitive_fg_color": "74757a", "insensitive_text_color": "6d6e73",
            "button_insensitive_fg_color": "74757a", "button_active": "8fb4ff", "border_color": "43454e",
        },
    },
    "light": {
        "from": "Breeze",
        "greys": [("000000", "000000"), ("232629", "1a1a1a"), ("bcbebf", "c4c4c4"), ("eff0f1", "f3f3f3"),
                  ("fcfcfc", "fbfbfb"), ("ffffff", "fdfdfd")],
        "accent": "3563d8",
        "scheme": {
            "text_color": "1a1a1a", "base_color": "fbfbfb", "insensitive_base_color": "eeeeee",
            "fg_color": "1a1a1a", "bg_color": "f3f3f3", "selected_fg_color": "ffffff",
            "selected_bg_color": "3563d8", "button_fg_color": "1a1a1a", "tooltip_fg_color": "1a1a1a",
            "tooltip_bg_color": "f9f9f9", "insensitive_fg_color": "9a9a9a", "insensitive_text_color": "9a9a9a",
            "button_insensitive_fg_color": "9a9a9a", "button_active": "3563d8", "border_color": "c4c4c4",
        },
    },
}


def rgb(text):
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4))


def mix(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def grey(level, greys):
    for (low, to_low), (high, to_high) in zip(greys, greys[1:]):
        if level <= rgb(high)[1]:
            span = rgb(high)[1] - rgb(low)[1]
            return mix(rgb(to_low), rgb(to_high), (level - rgb(low)[1]) / span if span else 0)
    return rgb(greys[-1][1])


def recolour(pixel, look):
    *colour, alpha = pixel
    # How much of the accent is in it, by how much bluer than red it is.
    accent = rgb(ACCENT)
    share = min(1, max(0, (colour[2] - colour[0] - 6) / (accent[2] - accent[0] - 6)))
    if share >= 0.99:
        return (*rgb(look["accent"]), alpha)
    under = [min(255, max(0, (c - a * share) / (1 - share))) for c, a in zip(colour, accent)]
    return (*mix(grey(under[1], look["greys"]), rgb(look["accent"]), share), alpha)


def main():
    if OUT.exists():
        shutil.rmtree(OUT)
    for name, look in LOOKS.items():
        source = THEMES / look["from"]
        out = OUT / name
        (out / "widgets").mkdir(parents=True)
        (out / "assets").mkdir()
        used = set()
        for widget in sorted((source / "gtk-2.0" / "widgets").iterdir()):
            text = widget.read_text()
            if widget.name == "menu":
                # The open menu's name is a picture in Breeze's blue. Filled
                # with the selection colour instead, it follows the accent.
                text, one = re.subn(r'\n    engine "pixmap"\n    \{\n    image\n.*?menubar-button.*?\n    \}\n', "\n", text, count=1, flags=re.S)
                text, two = re.subn(r"bg\[PRELIGHT\](\s*)= @selected_fg_color", r"bg[PRELIGHT]\1= @selected_bg_color", text)
                text, three = re.subn(r"bg\[PRELIGHT\](\s*)= @button_active", r"bg[PRELIGHT]\1= @selected_bg_color", text)
                assert one and two and three
                text = 'style "wildos-flat"\n{\n    GtkMenuItem::selected-shadow-type = GTK_SHADOW_NONE\n}\nclass "GtkMenuItem" style "wildos-flat"\n\n' + text
            used |= set(re.findall(r'"\.\./assets/([^"]+)"', text))
            (out / "widgets" / widget.name).write_text(text)
        for asset in sorted(used):
            if not (source / "assets" / asset).exists():
                continue
            image = Image.open(source / "assets" / asset).convert("RGBA")
            image.putdata([recolour(p, look) for p in image.getdata()])
            image.save(out / "assets" / asset, optimize=True)
        rc = (source / "gtk-2.0" / "gtkrc").read_text()
        rc = re.sub(r'"(\w+):#[0-9a-f]{6}"', lambda m: '"%s:#%s"' % (m[1], look["scheme"][m[1]]), rc)
        rc = re.sub(r"\A(#.*\n)+", "# Onyz OS, %s, for GTK 2. Written by generate-gtk2.py from Breeze GTK,\n"
                    "# LGPL-2.1-or-later.\n" % name, rc)
        (out / "gtkrc").write_text(rc)
    (OUT / "gtkrc").write_text("# The dark scheme is the default. gtk2-theme points each account at its own.\n"
                               'include "dark/gtkrc"\n')


main()
