"""Device checks must leave the desktop alone."""

import threading
import unittest
from pathlib import Path
from unittest.mock import patch

from tools import device_check


class WineTest(unittest.TestCase):
    def test_wine_cannot_install_menu_entries(self):
        for renderer in ("windows", "windows_forward"):
            with self.subTest(renderer=renderer), patch.object(device_check.load_check, "run", return_value=(0, "")) as run:
                device_check.in_wine(Path("game.exe"), Path("work"), "pictures", renderer, threading.Event(), 10)
                env = run.call_args.args[3]
                self.assertIn("winemenubuilder.exe=d", env["WINEDLLOVERRIDES"].split(";"))
