"""CI build command and SCons --cache-debug diagnostics."""

import unittest
from argparse import Namespace

from tools.ci_build import Summary, scons_command


class BuildTest(unittest.TestCase):
    def test_cache_counts_are_per_source_tree(self):
        log = Summary()
        for line in [
            "CacheRetrieve(godot-cpp/src/a.o):  retrieving from FFAA",
            "CacheRetrieve(src/factory/a.os):  retrieving from AA12",
            r"CacheRetrieve(src\dir\b.obj):  ABC4 not in cache",
            "CachePush(src/dir/b.obj):  pushing to ABC4",
            "CacheRetrieve(bin/foo.so):  retrieving from FFF1",
        ]:
            log.feed(line)
        self.assertEqual(log.objects, {"plugin": [1, 2], "godot-cpp": [1, 1]})
        self.assertEqual(log.used, {"FFAA", "AA12", "ABC4", "FFF1"})

    def test_distinct_targets(self):
        args = Namespace(platform="linux", arch="x86_64", target="template_debug", lto="none", simulator=False)
        self.assertIn("compiledb=yes", scons_command(args))
        self.assertIn("lto=none", scons_command(args))
        args.platform, args.arch, args.simulator = "ios", "arm64", True
        self.assertIn("ios_simulator=yes", scons_command(args))
        args.simulator = False
        self.assertNotIn("ios_simulator=yes", scons_command(args))
