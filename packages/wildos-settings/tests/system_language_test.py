#!/usr/bin/env python3
"""data/system-language: the computer's language follows the account's visible
language, including settings that only saved a regional format, and carries
all format variables with it. Run it with python3."""
import importlib.util
import os
import tempfile
import textwrap
import unittest
from importlib.machinery import SourceFileLoader
from types import SimpleNamespace

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'data', 'system-language')


def load_script():
    loader = SourceFileLoader('system_language', SCRIPT)
    spec = importlib.util.spec_from_loader(loader.name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


class SystemLanguage(unittest.TestCase):
    def setUp(self):
        self.module = load_script()
        self.module.ours = lambda code: code.split('_')[0]
        self.known = {
            'de_AT.UTF-8': 'de_AT.UTF-8',
            'de_DE.UTF-8': 'de_DE.UTF-8',
            'fr_FR.UTF-8': 'fr_FR.UTF-8',
        }

    def follow(self, settings):
        made = []
        writes = []
        person = SimpleNamespace(pw_name='tx')
        self.module.supported = lambda: self.known
        self.module.make = lambda locales, known: made.append(set(locales)) or True
        self.module.computer = lambda: {'LANG': 'fr_FR.UTF-8', 'LC_TIME': 'fr_FR.UTF-8'}
        self.module.set_computer = writes.append
        code = self.module.language_of(settings)
        self.module.follow(person, settings, code, [])
        return code, made, writes

    def test_saved_language_list_takes_priority(self):
        settings = {'LANGUAGE': 'de:en_GB:en', 'LANG': 'fr_FR.UTF-8'}
        self.assertEqual(self.module.language_of(settings), 'de')

    def test_regional_format_language_is_used_when_language_was_not_saved(self):
        self.assertEqual(self.module.language_of({'LANG': 'de_AT.UTF-8'}), 'de')
        self.assertEqual(self.module.language_of({'LANG': 'de_AT.utf8'}), 'de')

    def test_no_usable_language_is_no_choice(self):
        for settings in ({}, {'LANG': 'C.UTF-8'}, {'LANGUAGE': 'C:en_GB:en'},
                         {'LANG': 'POSIX'}, {'LANG': 'not_a_locale'}):
            self.assertEqual(self.module.language_of(settings), '')

    def test_follow_fills_every_format_from_the_regional_format(self):
        code, made, writes = self.follow({'LANG': 'de_AT.UTF-8'})
        self.assertEqual(code, 'de')
        self.assertEqual(len(writes), 1)
        wanted = writes[0]
        self.assertEqual(wanted['LANG'], 'de_AT.UTF-8')
        for key in self.module.FORMATS:
            self.assertEqual(wanted[key], 'de_AT.UTF-8', key)
        self.assertIn({'de_AT.UTF-8'}, made)

    def test_follow_keeps_a_regional_format_apart_from_display_language(self):
        code, _made, writes = self.follow({'LANGUAGE': 'de:en_GB:en', 'LANG': 'fr_FR.UTF-8'})
        self.assertEqual(code, 'de')
        wanted = writes[0]
        self.assertEqual(wanted['LANG'], 'de_DE.UTF-8')
        for key in self.module.FORMATS:
            self.assertEqual(wanted[key], 'fr_FR.UTF-8', key)

    def test_follow_keeps_a_single_format_override(self):
        settings = {'LANGUAGE': 'de:en_GB:en', 'LANG': 'de_AT.UTF-8', 'LC_TIME': 'fr_FR.UTF-8'}
        _code, _made, writes = self.follow(settings)
        wanted = writes[0]
        self.assertEqual(wanted['LC_TIME'], 'fr_FR.UTF-8')
        for key in self.module.FORMATS:
            if key != 'LC_TIME':
                self.assertEqual(wanted[key], 'de_AT.UTF-8', key)

    def test_set_computer_replaces_old_installer_formats(self):
        with tempfile.TemporaryDirectory() as folder:
            default = os.path.join(folder, 'locale.conf')
            with open(default, 'w', encoding='utf-8') as stream:
                stream.write(textwrap.dedent('''\
                    # keep this comment
                    LANG=fr_FR.UTF-8
                    LC_NUMERIC=fr_FR.UTF-8
                    LC_TIME=fr_FR.UTF-8
                    LANGUAGE=fr_FR:fr
                    '''))
            self.module.DEFAULT = default
            self.module.SYSTEMD = default
            wanted = {'LANG': 'de_AT.UTF-8',
                      **{key: 'de_AT.UTF-8' for key in self.module.FORMATS}}
            self.module.set_computer(wanted)
            with open(default, encoding='utf-8') as stream:
                text = stream.read()
            self.assertIn('# keep this comment\n', text)
            self.assertIn('LANG=de_AT.UTF-8\n', text)
            self.assertNotIn('fr_FR', text)
            self.assertNotIn('LANGUAGE=', text)
            for key in self.module.FORMATS:
                self.assertIn(f'{key}=de_AT.UTF-8\n', text)


if __name__ == '__main__':
    unittest.main()
