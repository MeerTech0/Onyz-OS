#!/usr/bin/env python3
"""src/diskpassword.cpp against real LUKS2 headers in files: a change that is
cut short at any point always leaves a password that opens the disk, and the
next start leaves exactly the one the account has. The recovery key and slots
with a token are never touched.

Changes a test account's password, so run it as root in a container only:
diskpassword_test.py PROGRAM (diskpassword_test.cpp built with -DWILDOS_TEST)."""
import json
import os
import subprocess
import sys
import tempfile
import unittest

PROGRAM = sys.argv.pop(1)
OLD, NEW, RECOVERY, PIN = 'old password 1', 'nëw password 2', 'ABCDE-FGHJK-LMNPQ-RSTUV-WXYZ2-34567', 'pin-1234'
JOURNAL = '/var/lib/wildos/disk-password/journal.json'
QUICK = ['--batch-mode', '--pbkdf', 'argon2id', '--pbkdf-force-iterations', '4', '--pbkdf-memory', '32', '--pbkdf-parallel', '1']


def cryptsetup(*args, stdin=''):
    return subprocess.run(['cryptsetup', *args], input=stdin.encode(), capture_output=True)


class DiskPassword(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.dir = folder.name
        if os.path.exists(JOURNAL):
            os.unlink(JOURNAL)
        subprocess.run(['chpasswd'], input=f'tester:{OLD}\n'.encode(), check=True)
        self.disk = self.make('root')
        self.crypttab([self.disk])

    def make(self, name, password=OLD):
        path = os.path.join(self.dir, name)
        with open(path, 'wb') as f:
            f.truncate(32 << 20)
        self.assertEqual(cryptsetup('luksFormat', '--type', 'luks2', *QUICK, path, '-', stdin=password).returncode, 0)
        self.add(path, password, RECOVERY)
        return path

    def add(self, path, password, new):
        key = os.path.join(self.dir, 'key')
        with open(key, 'w', encoding='utf-8') as f:
            f.write(new)
        self.assertEqual(cryptsetup('luksAddKey', *QUICK, '--key-file=-', path, key, stdin=password).returncode, 0)

    def crypttab(self, disks, extra=''):
        self.tab = os.path.join(self.dir, 'crypttab')
        with open(self.tab, 'w', encoding='utf-8') as f:
            f.write('# a comment\n' + ''.join(f'luks-{i} {d} none luks,discard\n' for i, d in enumerate(disks)) + extra)

    def program(self, *args, stop=''):
        done = subprocess.run([PROGRAM, *args], capture_output=True, text=True,
                              env={**os.environ, 'CRYPTTAB': self.tab, 'STOP': stop, 'LC_ALL': 'C.UTF-8'})
        self.said = done.stderr
        return done.returncode, done.stdout.strip()

    def opens(self, password, path=None):
        return cryptsetup('open', '--test-passphrase', '--batch-mode', '--key-file=-', path or self.disk, stdin=password).returncode == 0

    def slots(self, path=None):
        return set(json.loads(cryptsetup('luksDump', '--dump-json-metadata', path or self.disk).stdout)['keyslots'])

    def account_has(self, password):
        with open('/etc/shadow', encoding='utf-8') as f:
            kept = next(l for l in f if l.startswith('tester:')).split(':')[1]
        return subprocess.run(['perl', '-e', 'print crypt($ARGV[0], $ARGV[1])', password, kept],
                              capture_output=True, text=True).stdout == kept

    def settled(self, password, other, path=None):
        self.assertTrue(self.opens(password, path), 'the account password must open the disk')
        self.assertFalse(self.opens(other, path), 'the other one must not')
        self.assertTrue(self.opens(RECOVERY, path), 'the recovery key must')
        self.assertFalse(os.path.exists(JOURNAL))

    def test_both_change(self):
        self.assertEqual(self.program('change', 'tester', OLD, NEW), (0, 'changed'))
        self.assertTrue(self.account_has(NEW))
        self.settled(NEW, OLD)
        # And again, now that the password is no longer in the first slot.
        self.assertEqual(self.program('change', 'tester', NEW, OLD), (0, 'changed'))
        self.settled(OLD, NEW)
        self.assertEqual(len(self.slots()), 2)

    def test_power_cut_anywhere(self):
        for point, after in (('journal', OLD), ('added', OLD), ('tested', OLD), ('account', NEW), ('one-removed', NEW), ('removed', NEW)):
            with self.subTest(point):
                self.setUp()
                self.assertEqual(self.program('change', 'tester', OLD, NEW, stop=point)[0], 99)
                self.assertTrue(self.opens(after), 'before the next start')
                self.assertTrue(self.account_has(after))
                self.program('resume')
                self.settled(after, NEW if after == OLD else OLD)
                self.assertEqual(len(self.slots()), 2)

    def test_account_says_no(self):
        self.assertEqual(self.program('change', 'tester', OLD, NEW, 'refuse'), (0, 'account-refused'))
        self.assertTrue(self.account_has(OLD))
        self.settled(OLD, NEW)

    def test_disk_has_its_own(self):
        self.assertEqual(self.program('opens', OLD)[0], 0)
        self.assertEqual(self.program('opens', 'something else')[0], 1)
        self.assertEqual(self.program('change', 'tester', 'something else', NEW), (0, 'disk-refused'))
        self.assertTrue(self.account_has(OLD))
        self.settled(OLD, NEW)

    def test_recovery_key_is_no_password(self):
        self.assertEqual(self.program('opens', RECOVERY)[0], 1)
        self.assertEqual(self.program('change', 'tester', RECOVERY, NEW), (0, 'disk-refused'))
        self.settled(OLD, NEW)

    def test_slots_with_a_token(self):
        self.add(self.disk, OLD, PIN)
        cryptsetup('token', 'import', self.disk, stdin=json.dumps({'type': 'wildos-lockdown', 'keyslots': ['2']}))
        self.assertEqual(self.program('opens', PIN)[0], 1)
        self.assertEqual(self.program('change', 'tester', OLD, NEW), (0, 'changed'))
        self.assertTrue(self.opens(PIN))
        self.settled(NEW, OLD)

    def test_two_disks(self):
        second, other = self.make('home'), self.make('other', 'a third one')
        self.crypttab([self.disk, second, other], f'swap {self.make("swap")} /dev/urandom swap\n')
        self.assertEqual(self.program('change', 'tester', OLD, NEW), (0, 'changed'))
        self.settled(NEW, OLD)
        self.settled(NEW, OLD, second)
        self.assertTrue(self.opens('a third one', other))
        self.assertFalse(self.opens(NEW, other))
        self.assertTrue(self.opens(OLD, os.path.join(self.dir, 'swap')))

    def test_two_disks_cut_between(self):
        second = self.make('home')
        self.crypttab([self.disk, second])
        for point, after, other in (('added', OLD, NEW), ('one-removed', NEW, OLD)):
            subprocess.run(['chpasswd'], input=f'tester:{OLD}\n'.encode(), check=True)
            self.assertEqual(self.program('change', 'tester', OLD, NEW, stop=point)[0], 99)
            for path in (self.disk, second):
                self.assertTrue(self.opens(after, path))
            self.program('resume')
            for path in (self.disk, second):
                self.settled(after, other, path)

    def test_second_disk_full(self):
        """Nothing changes anywhere when one of them can't."""
        second = self.make('home')
        self.crypttab([self.disk, second])
        for i in range(30):
            self.add(second, OLD, f'filler {i}')
        self.assertEqual(self.program('change', 'tester', OLD, NEW), (0, 'disk-refused'))
        self.assertTrue(self.account_has(OLD))
        self.settled(OLD, NEW)
        self.settled(OLD, NEW, second)

    def test_old_journal_never_removes_the_last_password(self):
        """A journal from an earlier change, brought back with other files."""
        self.program('change', 'tester', OLD, NEW, stop='tested')
        with open(JOURNAL, encoding='utf-8') as f:
            stale = f.read()
        self.program('resume')
        self.assertEqual(self.program('change', 'tester', OLD, NEW), (0, 'changed'))
        for shadow in (OLD, 'a password from elsewhere'):
            subprocess.run(['chpasswd'], input=f'tester:{shadow}\n'.encode(), check=True)
            os.makedirs(os.path.dirname(JOURNAL), exist_ok=True)
            with open(JOURNAL, 'w', encoding='utf-8') as f:
                f.write(stale)
            before = self.slots()
            self.program('resume')
            self.assertEqual(self.slots(), before)
            self.assertTrue(self.opens(NEW))

    def test_journal_holds_no_password(self):
        self.program('change', 'tester', OLD, NEW, stop='tested')
        with open(JOURNAL, encoding='utf-8') as f:
            text = f.read()
        self.assertNotIn(OLD, text)
        self.assertNotIn('password 2', text)
        self.assertEqual(os.stat(JOURNAL).st_mode & 0o777, 0o600)


if __name__ == '__main__':
    unittest.main()
