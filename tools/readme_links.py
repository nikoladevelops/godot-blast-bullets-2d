"""The README of a package: its links and pictures lead to GitHub.

    python3 tools/readme_links.py addons/<plugin>/README.md [--ref v5.0.0]

In the repository they are relative ("showcase/logo.png", "QUICKSTART.md"); next to the plugin
in somebody's project those files do not exist. Links become https://github.com/<repo>/blob/<ref>/...
(a folder: tree), pictures https://raw.githubusercontent.com/<repo>/<ref>/... <ref> is the given
one, else the tag this commit has, else main. The repository: $GITHUB_REPOSITORY, else the remote
"origin". tools/check_release_package.py refuses a package with a relative link in it.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PICTURES = (".png", ".jpg", ".jpeg", ".gif", ".webp", ".svg", ".mp4")
CODE = re.compile(r"^(?:```|~~~).*?^(?:```|~~~)[^\n]*$|`[^`\n]+`", re.S | re.M)
# ](target "title")  |  src="target"  href='target'  |  [name]: target
LINK = re.compile(r"""(\]\(\s*<?|\b(?:src|href|srcset)\s*=\s*["']|^\[[^\]\n]+\]:\s*<?)([^\s"'<>)]+)""", re.M)
ELSEWHERE = re.compile(r"[a-z][a-z0-9+.-]*:|//|#", re.I)


def relative_links(text: str) -> list[str]:
    """What only leads somewhere inside the repository. Code samples do not count."""
    spans = [m.span() for m in CODE.finditer(text)]
    return [m.group(2) for m in LINK.finditer(text) if _counts(m, spans)]


def _counts(m: re.Match[str], code: list[tuple[int, int]]) -> bool:
    return not ELSEWHERE.match(m.group(2)) and not any(a <= m.start(2) < b for a, b in code)


def absolute_links(text: str, repo: str, ref: str, root: Path = ROOT) -> str:
    spans = [m.span() for m in CODE.finditer(text)]

    def fix(m: re.Match[str]) -> str:
        if not _counts(m, spans):
            return m.group(0)
        path = re.sub(r"^(?:\./|/)+", "", m.group(2))
        bare = re.split(r"[?#]", path)[0]
        if bare.lower().endswith(PICTURES):
            return f"{m.group(1)}https://raw.githubusercontent.com/{repo}/{ref}/{path}"
        kind = "tree" if (root / bare).is_dir() else "blob"
        return f"{m.group(1)}https://github.com/{repo}/{kind}/{ref}/{path}"

    return LINK.sub(fix, text)


def _git(*args: str) -> str:
    done = subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, text=True)
    return done.stdout.strip() if done.returncode == 0 else ""


def repository() -> str:
    """owner/name, or "" when this checkout has no GitHub remote."""
    named = os.environ.get("GITHUB_REPOSITORY", "")
    found = re.search(r"github\.com[:/]([^/\s]+/[^/\s]+?)(?:\.git)?/?$", _git("remote", "get-url", "origin"))
    return named or (found.group(1) if found else "")


def reference() -> str:
    return (_git("tag", "--points-at", "HEAD").splitlines() or ["main"])[0]


def for_package(text: str, ref: str = "") -> str:
    repo = repository()
    if not repo:
        print("Warning: no GitHub remote: the links of the README stay relative.", file=sys.stderr)
        return text
    return absolute_links(text, repo, ref or reference())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("readme", type=Path, help="the copy in the package (changed in place)")
    parser.add_argument("--ref", default="", help="tag or branch the links lead to")
    args = parser.parse_args()
    if args.readme.resolve().parent == ROOT:
        parser.error("this is the README of the repository: give the copy in the package")
    text = args.readme.read_text(encoding="utf-8")
    changed = for_package(text, args.ref)
    args.readme.write_text(changed, encoding="utf-8", newline="\n")
    left = relative_links(changed)
    print(f"{args.readme}: {len(relative_links(text))} links made absolute, {len(left)} left")
    return int(bool(left))


if __name__ == "__main__":
    sys.exit(main())
