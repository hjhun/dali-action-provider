#!/usr/bin/env python3
"""Unit tests for scripts/verify_dlog.py."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import verify_dlog  # noqa: E402


SAMPLE_HAPPY = """\
12-20 06:00:01.001+0900 D/SDBD_TRACE_SDB (P  393, T  393): shell command : grep -E 'DALI_|ONEUI_' SIGSEGV
12-20 06:00:01.100+0900 I/DALI_TRACE (P 1234, T 1234): evt=state_reload_ok app=org.tizen.dali.settings target=state.db status=ok detail=gen=1
12-20 06:00:01.120+0900 I/DALI_TRACE (P 1234, T 1234): evt=ui_resized app=org.tizen.dali.settings target=window status=ok detail=1024x768_expanded
12-20 06:00:01.150+0900 I/DALI_TRACE (P 1234, T 1234): evt=ui_created app=org.tizen.dali.settings target=org.tizen.dali.settings status=ok detail=gen=1
12-20 06:00:02.010+0900 I/DALI_TRACE (P 1234, T 1234): evt=ui_nav_selected app=org.tizen.dali.settings target=settings.nav.bluetooth status=ok detail=-
12-20 06:00:02.020+0900 I/DALI_TRACE (P 1234, T 1234): evt=state_write_ok app=org.tizen.dali.settings target=ui.active_page status=ok detail=len=9
12-20 06:00:02.500+0900 I/DALI_TRACE (P 1234, T 1234): evt=ui_focus_changed app=org.tizen.dali.settings target=settings.nav.all status=ok detail=-
"""

SAMPLE_NEGATIVE = """\
12-20 06:01:01.100+0900 I/DALI_TRACE (P 2000, T 2000): evt=ui_created app=org.tizen.dali.settings target=org.tizen.dali.settings status=ok detail=gen=2
12-20 06:01:02.000+0900 W/DALI_TRACE (P 2000, T 2000): evt=action_err app=org.tizen.dali.settings target=View_FindById status=err detail=not_found=bad_id
"""


class VerifyDlogTest(unittest.TestCase):
    def test_happy_sequence_passes_and_ignores_sdbd_echo(self) -> None:
        res = verify_dlog.verify_dlog_text(
            SAMPLE_HAPPY,
            app_filter="org.tizen.dali.settings",
            expected=[
                "ui_created",
                "ui_click|ui_nav_selected|ui_switch_toggled",
                "state_write_ok",
            ],
        )
        self.assertTrue(res.ok, res.failures)
        self.assertEqual(res.trace_count, 6)
        self.assertEqual(len(res.matched_events), 3)

    def test_missing_sequence_event_fails(self) -> None:
        res = verify_dlog.verify_dlog_text(
            SAMPLE_HAPPY,
            app_filter="org.tizen.dali.settings",
            expected=["ui_created", "ui_checkbox_toggled"],
        )
        self.assertFalse(res.ok)
        self.assertTrue(any("ui_checkbox_toggled" in f for f in res.failures))

    def test_happy_mode_rejects_unexpected_ef_and_crash(self) -> None:
        bad = (
            SAMPLE_HAPPY
            + "12-20 06:00:03.000+0900 E/DALI_SETTINGS_UI (P 1234, T 1234): boom\n"
            + "12-20 06:00:03.100+0900 F/CRASH (P 1234, T 1234): caught SIGSEGV\n"
        )
        res = verify_dlog.verify_dlog_text(bad, app_filter="org.tizen.dali.settings")
        self.assertFalse(res.ok)
        self.assertTrue(any("unexpected E/DALI_SETTINGS_UI" in f for f in res.failures))
        self.assertTrue(any("SIGSEGV" in f for f in res.failures))

    def test_happy_mode_rejects_state_write_err_and_plugin_ipc_err(self) -> None:
        bad = (
            SAMPLE_HAPPY + "12-20 06:00:03.000+0900 E/DALI_TRACE (P 1234, T 1234): "
            "evt=state_write_err app=org.tizen.dali.settings target=k status=err detail=disk_full\n"
            + "12-20 06:00:03.100+0900 E/DALI_TRACE (P 1234, T 1234): "
            "evt=plugin_ipc_err app=org.tizen.dali.settings target=p status=err detail=timeout\n"
        )
        res = verify_dlog.verify_dlog_text(bad, app_filter="org.tizen.dali.settings")
        self.assertFalse(res.ok)
        self.assertTrue(any("state_write_err" in f for f in res.failures))
        self.assertTrue(any("plugin_ipc_err" in f for f in res.failures))

    def test_negative_mode_accepts_action_err_and_rejects_crash(self) -> None:
        ok_res = verify_dlog.verify_dlog_text(
            SAMPLE_NEGATIVE,
            app_filter="org.tizen.dali.settings",
            mode="negative",
            expected=["ui_created", "action_err:err"],
        )
        self.assertTrue(ok_res.ok, ok_res.failures)

        # Same negative log fails in happy mode without allow_action_err.
        happy_res = verify_dlog.verify_dlog_text(
            SAMPLE_NEGATIVE,
            app_filter="org.tizen.dali.settings",
            mode="happy",
        )
        self.assertFalse(happy_res.ok)
        self.assertTrue(any("action_err" in f for f in happy_res.failures))

        # Crash still fails in negative mode.
        crash_neg = (
            SAMPLE_NEGATIVE
            + "12-20 06:01:02.100+0900 F/libc (P 2000, T 2000): received SIGABRT\n"
        )
        bad_neg = verify_dlog.verify_dlog_text(
            crash_neg,
            app_filter="org.tizen.dali.settings",
            mode="negative",
            expected=["action_err:err"],
        )
        self.assertFalse(bad_neg.ok)
        self.assertTrue(any("SIGABRT" in f for f in bad_neg.failures))

    def test_app_filter_isolates_packages(self) -> None:
        res = verify_dlog.verify_dlog_text(
            SAMPLE_HAPPY,
            app_filter="org.tizen.dali.calendar",
            expected=["ui_created"],
        )
        self.assertFalse(res.ok)
        self.assertEqual(res.trace_count, 0)


if __name__ == "__main__":
    unittest.main()
