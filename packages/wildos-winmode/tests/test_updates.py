"""Settings' Windows updates: installed weekly while no app is open, only
when chosen, and never for the person's own Windows."""

import json
import unittest
from types import SimpleNamespace
from unittest import mock

from winmode import lifecycle, system

WEEK = system.INSTALL_UPDATES_EVERY


def service(battery=False, **state):
    svc = system.Service.__new__(system.Service)
    svc.domain, svc.busy_action, svc.updates_running = "w", None, False
    svc.updates_tried = -system.INSTALL_UPDATES_RETRY
    svc.update_checked = 50.0
    svc.power = SimpleNamespace(on_battery=battery)
    svc.state = dict({"when_idle": "automatic", "updates": "weekly"}, **state)
    svc.life = lifecycle.Lifecycle(60)
    svc.life.update(0, vm_state="running", windows=0)
    svc.save_state = svc.changed = svc.schedule_idle = lambda: None
    svc.weights = []
    svc.set_cpu_weight = svc.weights.append
    return svc


def due(svc, vm="running", now=10 * WEEK, up=100.0):
    with mock.patch.object(system.virsh, "state", lambda d: vm), mock.patch.object(system.time, "time", lambda: now), \
            mock.patch.object(system.time, "monotonic", lambda: up):
        return svc.updates_due()


class WeeklyUpdates(unittest.TestCase):
    def test_only_when_chosen_and_a_week_after_the_last(self):
        self.assertTrue(due(service()))
        self.assertFalse(due(service(updates="manual")))
        self.assertFalse(due(service(updates=None)))
        self.assertFalse(due(service(updates_at=9.5 * WEEK)))
        self.assertTrue(due(service(updates_at=9 * WEEK)))
        # The clock was ahead when they were last installed.
        self.assertTrue(due(service(updates_at=12 * WEEK)))

    def test_not_on_battery_not_for_an_own_windows_not_twice(self):
        self.assertFalse(due(service(battery=True)))
        self.assertFalse(due(service(existing={"account": "XPS"})))
        self.assertFalse(due(service(), vm="paused"))
        svc = service()
        svc.updates_tried = 0.0
        self.assertFalse(due(svc))

    def install(self, svc, result):
        def in_thread(work, done):
            try:
                r = work()
            except Exception as e:
                r = e
            done(r)
        with mock.patch.object(system.dbusutil, "in_thread", in_thread), \
                mock.patch.object(system.qga, "start_powershell", lambda d, s: 7), \
                mock.patch.object(system.qga, "running", lambda d, pid: False), \
                mock.patch.object(system.qga, "read_file", lambda d, p: result):
            svc.install_updates()

    def test_a_finished_round_is_remembered_and_asks_about_a_restart(self):
        svc = service()
        self.install(svc, json.dumps({"ok": True, "installed": ["KB1"], "restart": True}).encode())
        self.assertIn("updates_at", svc.state)
        self.assertEqual(svc.update_checked, -system.UPDATE_CHECK_EVERY)
        self.assertFalse(svc.updates_running)
        self.assertFalse(svc.life.busy())
        self.assertEqual(svc.weights, [system.BACKGROUND_CPU_WEIGHT, 100])

    def test_a_failed_round_is_tried_again(self):
        for result in (json.dumps({"ok": False, "error": "0x8024402C"}).encode(), None, b"half"):
            svc = service()
            self.install(svc, result)
            self.assertNotIn("updates_at", svc.state)
            self.assertFalse(svc.updates_running)
            self.assertFalse(svc.life.busy())

    def test_an_update_to_finish_is_remembered_until_windows_is_back(self):
        svc = service()
        with mock.patch.object(system.qga, "run", lambda d, p, a, t=0: (0 if "RebootRequired" in a[1] else 1, "", "")):
            svc.note_waiting_update()
        self.assertTrue(svc.state["finishing_updates"])
        with mock.patch.object(system.qga, "run", lambda d, p, a, t=0: (1, "", "")):
            svc.note_waiting_update()
        self.assertFalse(svc.state["finishing_updates"])


if __name__ == "__main__":
    unittest.main()
