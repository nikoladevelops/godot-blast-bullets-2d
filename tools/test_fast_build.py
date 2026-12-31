"""The "nothing to build" check: what a build runs with is no input of it."""

import unittest

from tools import fast_build


class BuildInputsTest(unittest.TestCase):
    def test_a_job_share_of_the_computer_is_no_input(self):
        plain = fast_build.build_inputs(["scons"], {})
        self.assertEqual(plain, fast_build.build_inputs(["scons"], {"GODOTPP_JOBS": "9", "SCONSFLAGS": " -j9", "GODOTPP_NONINTERACTIVE": "1"}))
        self.assertEqual(plain, fast_build.build_inputs(["scons"], {"SCONSFLAGS": "--jobs=4"}))

    def test_what_changes_the_result_is_an_input(self):
        plain = fast_build.build_inputs(["scons"], {})
        for env in ({"GODOTPP_COMPILER": "gcc"}, {"SCONSFLAGS": "-j9 lto=full"}, {"CXX": "other"}):
            self.assertNotEqual(plain, fast_build.build_inputs(["scons"], env), env)


if __name__ == "__main__":
    unittest.main()
