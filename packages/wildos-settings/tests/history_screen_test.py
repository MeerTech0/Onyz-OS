#!/usr/bin/env python3
"""data/settings-history: what locked the screen, started the screen saver or
put the PC to sleep, from the lines KWin's screen saver effect writes and
logind's own. Run it with python3."""
import importlib.machinery
import importlib.util
import json
import os
import time
import unittest
from unittest import mock

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'data', 'settings-history')
loader = importlib.machinery.SourceFileLoader('settings_history', SCRIPT)
spec = importlib.util.spec_from_loader('settings_history', loader)
sh = importlib.util.module_from_spec(spec)
with mock.patch('sys.dont_write_bytecode', True):
    loader.exec_module(sh)


class Screen(unittest.TestCase):
    def setUp(self):
        self.t0 = time.time() - 3600
        self.entries = []
        for name, value in (('lid_switches', lambda *a: []), ('uid_of', lambda n: 1000 if n == 'dana' else 0),
                            ('real_name', lambda n: 'Dana'), ('read_json', lambda path, default: default)):
            p = mock.patch.object(sh, name, value)
            p.start()
            self.addCleanup(p.stop)

    def entry(self, at, message, **fields):
        self.entries.append({'__REALTIME_TIMESTAMP': str(int((self.t0 + at) * 1e6)), 'MESSAGE': message, **fields})

    def screen(self, at, what, reason='', start=None, end=None, uid='1000'):
        line = {'what': what, 'reason': reason, 'start': self.t0 + (at if start is None else start)}
        if end is not None:
            line['end'] = self.t0 + end
        self.entry(at, 'SCREEN ' + json.dumps(line), SYSLOG_IDENTIFIER='wildos-screen', _UID=uid)

    def logind(self, at, message, **fields):
        self.entry(at, message, _COMM='systemd-logind', **fields)

    def sleep(self, at, woke):
        self.logind(at - 2, 'The system will suspend now!', MESSAGE_ID=sh.LOGIND_ASKED, ACTION='suspend', OPERATOR='dana')
        self.entry(at, 'Performing sleep operation', MESSAGE_ID=sh.SLEEP_START, SLEEP='suspend')
        self.entry(woke, 'System returned from sleep', MESSAGE_ID=sh.SLEEP_STOP, SLEEP='suspend')

    def events(self):
        store = sh.Store()
        with mock.patch.object(sh, 'journal_entries', lambda state: iter(sorted(self.entries, key=lambda e: int(e['__REALTIME_TIMESTAMP'])))):
            sh.Journal(store, {}).run()
        return {e['kind']: e for e in store.events.values()}

    def test_lock_and_unlock_are_one_event_of_that_account(self):
        self.screen(0, 'lock', 'idle')
        self.screen(60, 'lock', start=0, end=60)
        found = self.events()
        self.assertEqual(found['lock']['data']['reason'], 'idle')
        self.assertAlmostEqual(found['lock']['data']['end'], self.t0 + 60, 2)
        self.assertEqual(found['lock']['uid'], 1000)

    def test_saver(self):
        self.screen(0, 'saver', 'corner')
        self.screen(9, 'saver', 'corner', start=0, end=9)
        self.assertEqual(self.events()['saver']['data']['reason'], 'corner')

    def test_sleep_from_being_left_idle(self):
        self.screen(98, 'sleep', 'idle')
        self.screen(99, 'lock', 'idle')
        self.sleep(100, 500)
        found = self.events()
        self.assertEqual(found['sleep']['data']['reason'], 'idle')
        self.assertEqual(found['sleep']['data']['slept'], 400)
        self.assertEqual(found['lock']['data']['reason'], 'idle')

    def test_sleep_someone_chose_locks_because_of_the_sleep(self):
        self.screen(98, 'sleep', 'asked')
        self.screen(99, 'lock', 'asked')
        self.sleep(100, 500)
        found = self.events()
        self.assertEqual(found['sleep']['data']['reason'], 'asked')
        self.assertEqual(found['lock']['data']['reason'], 'sleep')

    def test_sleep_without_the_note_reads_as_before(self):
        self.sleep(100, 500)
        self.assertEqual(self.events()['sleep']['data']['reason'], 'person')

    def test_lid(self):
        self.logind(0, 'Lid closed.')
        self.screen(1, 'lock', 'asked')
        self.assertEqual(self.events()['lock']['data']['reason'], 'lid')

    def test_lid_woke_it(self):
        self.logind(0, 'Lid closed.')
        self.sleep(5, 500)
        self.logind(501, 'Lid opened.')
        data = self.events()['sleep']['data']
        self.assertEqual((data['reason'], data['woke_by']), ('lid', 'lid'))

    def test_nothing_from_a_system_account_or_odd_lines(self):
        self.screen(0, 'lock', 'idle', uid='0')
        self.screen(1, 'shutdown', 'idle')
        self.entry(2, 'SCREEN nonsense', SYSLOG_IDENTIFIER='wildos-screen', _UID='1000')
        self.assertEqual(self.events(), {})


if __name__ == '__main__':
    unittest.main()
