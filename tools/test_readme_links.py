"""The README of a package has no link into the repository left (tools/readme_links.py)."""

import tempfile
import unittest
from pathlib import Path

from tools.check_release_package import dead_links
from tools.readme_links import ROOT, absolute_links, relative_links

RAW = "https://raw.githubusercontent.com/me/it/v1/"
BLOB = "https://github.com/me/it/blob/v1/"


class ReadmeLinksTest(unittest.TestCase):
    def test_each_kind_of_link(self):
        for given, wanted in {
            "[a](QUICKSTART.md#step-1)": f"[a]({BLOB}QUICKSTART.md#step-1)",
            "[a](./tools)": "[a](https://github.com/me/it/tree/v1/tools)",
            '![a](showcase/a.png "title")': f'![a]({RAW}showcase/a.png "title")',
            '<img src="showcase/a.webp" width="3"/>': f'<img src="{RAW}showcase/a.webp" width="3"/>',
            "<a href='LICENSE.md'>": f"<a href='{BLOB}LICENSE.md'>",
            "[a]: docs/a.md": f"[a]: {BLOB}docs/a.md",
        }.items():
            self.assertEqual(absolute_links(given, "me/it", "v1"), wanted)
            self.assertEqual(len(relative_links(given)), 1, given)

    def test_what_stays_as_it_is(self):
        for text in ["[a](#install)", "[a](https://x.org/a.png)", "[a](mailto:a@b.c)", "`[a](b.md)`", "```gdscript\nx[1](node.png)\n```"]:
            self.assertEqual(absolute_links(text, "me/it", "v1"), text)
            self.assertEqual(relative_links(text), [], text)

    def test_nothing_is_left_in_ours_and_every_target_exists(self):
        text = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertEqual(relative_links(absolute_links(text, "me/it", "v1")), [])
        for link in relative_links(text):
            self.assertTrue((ROOT / link.split("#")[0]).exists(), link)

    def test_the_package_check_refuses_a_relative_link(self):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / "README.md").write_text("[a](QUICKSTART.md) [b](https://x.org)", encoding="utf-8")
            self.assertEqual(len(dead_links(Path(folder))), 1)
            (Path(folder) / "README.md").write_text("[b](https://x.org)", encoding="utf-8")
            self.assertEqual(dead_links(Path(folder)), [])


if __name__ == "__main__":
    unittest.main()
