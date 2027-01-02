import unittest

from device_tables import parse_speed

HEADER = "mobile, ms: logic = the factory's tick, script = the scene's own calls\n"
ROW = (
    "zones_10k_flight    fps  45.2 logic   5.27 /  6.30  frame  22.26 /  28.02"
    "  script   0.10  draw calls    20  gpu  3.96  bullets  10000  objects +-27675"
)


class DeviceTablesTest(unittest.TestCase):
    def test_reads_tick_times_without_final_newline(self):
        self.assertEqual(
            parse_speed(HEADER + ROW, "mobile"),
            {"zones_10k_flight": ("45.2", "5.27", "6.30", "20", "10000")},
        )

    def test_rejects_wrong_renderer_truncated_and_duplicate_rows(self):
        for report in (HEADER.replace("mobile", "gl_compatibility") + ROW, HEADER + ROW.split("objects")[0], HEADER + ROW + "\n" + ROW):
            with self.subTest(report=report), self.assertRaises(ValueError):
                parse_speed(report, "mobile")
