#!/usr/bin/python3
"""settings-browser: whose packages a source may offer, Firefox's language,
and what it refuses."""
import importlib.machinery
import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "data", "settings-browser")
loader = importlib.machinery.SourceFileLoader("settings_browser", SCRIPT)
sb = importlib.util.module_from_spec(importlib.util.spec_from_loader("settings_browser", loader))
loader.exec_module(sb)

OFFERED = {"firefox-l10n-" + c for c in ("de", "pt-br", "pt-pt", "es-es", "nb-no", "sv-se", "zh-cn", "zh-tw", "en-gb")}


class Language(unittest.TestCase):
    def pack(self, text):
        with tempfile.NamedTemporaryFile("w") as f:
            f.write(text)
            f.flush()
            return sb.language_pack(sb.languages(path=f.name), OFFERED)

    def test_packs(self):
        for text, want in (("LANG=de_DE.UTF-8\n", "de"), ('LANG="pt_BR.UTF-8"\n', "pt-br"), ("LANG=pt_PT.UTF-8\n", "pt-pt"),
                           ("LANG=es_CO.UTF-8\n", "es-es"), ("LANG=nb_NO.UTF-8\n", "nb-no"), ("LANG=sv_SE.UTF-8\n", "sv-se"),
                           ("LANG=zh_TW.UTF-8\n", "zh-tw"), ("LANG=en_GB.UTF-8\n", "en-gb"),
                           ("LANG=en_GB.UTF-8\nLANGUAGE=de:en\n", "de")):
            self.assertEqual(self.pack(text), "firefox-l10n-" + want, text)

    def test_none(self):
        for text in ("LANG=en_US.UTF-8\n", "LANG=C.UTF-8\n", "", "LANG=xx_XX.UTF-8\n"):
            self.assertIsNone(self.pack(text), text)


class Asked(unittest.TestCase):
    def test_only_what_it_knows(self):
        for args in ([], ["install"], ["install", "edge"], ["install", "../chrome"], ["remove", "chrome"],
                     ["install", "chrome", "--limit", "x"], ["install", "chrome", "extra"]):
            r = subprocess.run([sys.executable, SCRIPT] + args, capture_output=True)
            self.assertEqual(r.returncode, 2, args)

    def test_every_browser_has_its_key(self):
        for name in sb.BROWSERS:
            with open(os.path.join(HERE, "..", "data", "browser-keys", name + ".asc"), encoding="ascii") as f:
                self.assertIn("BEGIN PGP PUBLIC KEY BLOCK", f.read())


if __name__ == "__main__":
    unittest.main()
