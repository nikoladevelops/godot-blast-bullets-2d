"""Contract for game logs, including browser and logcat prefixes."""

import unittest

from tools.load_check import problems

CHECKS = ["HIT", "MISS", "PATTERN", "LASER", "STATUS", "POOL", "SIGNAL", "RESOURCE", "DRAW"]
LOG = ["[log] GODOTPP_CHECK_OK Plugin successfully loaded on Linux"]
LOG += [f"[log] GODOTPP_CHECK_{name} ok details" for name in CHECKS]
LOG += ["[log] GODOTPP_CHECK_DONE"]


class RuntimeLogTest(unittest.TestCase):
    def test_complete(self):
        self.assertEqual(problems("\n".join(LOG), None), [])
        self.assertEqual(problems(LOG[0], need_game=False), [])

    def test_every_line_required(self):
        for i, line in enumerate(LOG):
            with self.subTest(line=line):
                self.assertTrue(problems("\n".join(LOG[:i] + LOG[i + 1 :]), None))

    def test_bad_result_even_if_followed_by_success(self):
        for line in LOG[1:-1]:
            with self.subTest(line=line):
                self.assertTrue(problems("\n".join([line.replace(" ok ", " failed "), *LOG])))

    def test_headless_only(self):
        skipped = "\n".join(LOG).replace("DRAW ok details", "DRAW skipped (headless)")
        self.assertEqual(problems(skipped), [])
        self.assertTrue(problems(skipped, require_draw=True))
        self.assertTrue(problems(skipped.replace("DRAW", "DRAW bogus")))
        self.assertTrue(problems(skipped.replace("HIT ok details", "HIT skipped (headless)")))

    def test_game_stopped(self):
        self.assertTrue(problems("\n".join(LOG), -9))
        self.assertTrue(problems("\n".join(LOG[:-1] + ["(no GODOTPP_CHECK_DONE line within 30 s)"]), None))

    def test_generic_project(self):
        from unittest.mock import patch
        from pathlib import Path

        with patch("tools.load_check.CHECK_PROJECT", Path("empty-project")):
            self.assertEqual(problems("\n".join([LOG[0], LOG[-1]])), [])
