#!/usr/bin/python3
"""Types every key of the Bangla (Jatiya 2018) typing method through libm17n.

    bangla_jatiya_test.py [DIRECTORY]

DIRECTORY holds bn-jatiya-2018.mim, data/m17n by default. The expected
characters are read off the chart of BDS 1738:2018 itself, one row of keys at
a time, not out of the .mim file. Needs libm17n-0 and m17n-db.
"""

import ctypes
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ["M17NDIR"] = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "../data/m17n"))

core = ctypes.CDLL("libm17n-core.so.0", mode=ctypes.RTLD_GLOBAL)
m17n = ctypes.CDLL("libm17n.so.0", mode=ctypes.RTLD_GLOBAL)
P = ctypes.c_void_p
for lib, name, result, arguments in (
    (core, "msymbol", P, [ctypes.c_char_p]),
    (core, "mtext", P, []),
    (core, "mtext_len", ctypes.c_int, [P]),
    (core, "mtext_ref_char", ctypes.c_int, [P, ctypes.c_int]),
    (m17n, "minput_open_im", P, [P, P, P]),
    (m17n, "minput_create_ic", P, [P, P]),
    (m17n, "minput_filter", ctypes.c_int, [P, P, P]),
    (m17n, "minput_lookup", ctypes.c_int, [P, P, P, P]),
    (m17n, "minput_reset_ic", None, [P]),
):
    getattr(lib, name).restype = result
    getattr(lib, name).argtypes = arguments
m17n.m17n_init()

method = m17n.minput_open_im(core.msymbol(b"bn"), core.msymbol(b"jatiya-2018"), None)
if not method:
    sys.exit("libm17n could not open bn jatiya-2018")

ZWNJ, ZWJ = "\u200c", "\u200d"


def typed(keys):
    """What an app receives, as fcitx5-m17n feeds the library: a key it does
    not take is typed as itself."""
    context = m17n.minput_create_ic(method, None)
    out = ""
    for key in keys:
        symbol = core.msymbol(key.encode())
        if m17n.minput_filter(context, symbol, None):
            continue
        text = core.mtext()
        unused = m17n.minput_lookup(context, symbol, None, text)
        out += "".join(chr(core.mtext_ref_char(text, i)) for i in range(core.mtext_len(text)))
        if unused:
            out += key
    # Leaving the text box gives up what is still pending.
    text = core.mtext()
    m17n.minput_filter(context, core.msymbol(b"nil"), None)
    m17n.minput_lookup(context, core.msymbol(b"nil"), None, text)
    out += "".join(chr(core.mtext_ref_char(text, i)) for i in range(core.mtext_len(text)))
    return out


# Keys, then what the chart shows for them alone and after the link key (G).
CHART = [
    ("1234567890-", "১২৩৪৫৬৭৮৯০-", "৴৵৶৷৸৻৺ৡঌ৹×"),
    ("~!@#$%&*()+", "“!@#৳%ঁ*()+", None),
    ("!#$%^&*()_", None, "ঀঽ৲ৄৠৼৣৢ৽÷"),
    ("qwertyuio", "ঙযডপটচজহগ", None),
    ("QWERTYUIO", ["ং", "\u09df", "ঢ", "ফ", "ঠ", "ছ", "ঝ", "ঞ", "ঘ"], None),
    ("pP\\|", ["\u09dc", "\u09dd", "ৎ", "ঃ"], None),
    ("asdf", "ৃুিা", "ঋউইআ"),
    ("SDF", "ূীঅ", None),
    ("SD", None, "ঊঈ"),
    ("ghjkl;'", "্বকতদ;’", None),
    ("GHJKL:\"", "।ভখথধ:”", None),
    ("G", None, "॥"),
    ("AzZ", ["র্", "্র", "্য"], None),
    ("xcvbnm,./", "ওেরনসম,./", None),
    ("XCVBNM<>?", "ৗৈলণষশ<>?", None),
    ("cCX,.", None, "এঐঔৰৱ"),
    ("`[]{}=", "‘[]{}=", None),
    ("~", None, "~"),
]

# Whole words and the joins the keys make together.
WORDS = [
    ("hfQVf", "বাংলা"),
    ("hfQVflcM", "বাংলাদেশ"),
    ("jgk", "ক্ত"),
    ("jgN", "ক্ষ"),
    ("ugI", "জ্ঞ"),
    ("jcf", "কো"),
    ("jcX", "কৌ"),
    ("rzd", "প্রি"),
    ("AjD", "র্কী"),
    ("vZfh", "র" + ZWJ + "্যাব"),
    ("Aw", "র্য"),
    ("jggk", "ক্" + ZWNJ + "ত"),
    ("gfmdG", "আমি।"),
    ("nvjfv", "সরকার"),
    ("m x", "ম ও"),
]

wrong = checked = 0


def check(keys, wanted):
    global wrong, checked
    checked += 1
    got = typed(keys)
    if got != wanted:
        wrong += 1
        points = lambda s: " ".join("U+%04X" % ord(c) for c in s)
        print("%r gave %s, wanted %s" % (keys, points(got), points(wanted)))


for keys, plain, linked in CHART:
    for outputs, before in ((plain, ""), (linked, "g")):
        if outputs is not None:
            assert len(keys) == len(outputs), keys
            for key, wanted in zip(keys, outputs):
                check(before + key, wanted)
for keys, wanted in WORDS:
    check(keys, wanted)

print("%d of %d right" % (checked - wrong, checked))
sys.exit(1 if wrong else 0)
