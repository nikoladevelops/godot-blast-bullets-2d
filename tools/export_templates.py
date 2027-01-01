"""Installs Godot's official export templates for some platforms only, where your
Godot editor looks for them, without downloading the whole 1.3 GB archive: the
archive is a zip, so only its index and the files you need are fetched (HTTP
range requests).

    python setup.py install-templates linux web          # for your Godot editor's version
    python setup.py install-templates android --godot 4.8-rc3
    python setup.py install-templates --list             # what each platform takes

Platforms: linux, windows, macos, ios, android, web (several may be given).
The editor's own Editor > Manage Export Templates does the same for all of them.
"""

from __future__ import annotations

import argparse
import http.client
import io
import os
import platform
import re
import subprocess
import sys
import time
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

# Files of the archive's templates/ folder each platform needs (prefix match).
PLATFORM_FILES: dict[str, tuple[str, ...]] = {
    "linux": ("linux_",),
    "windows": ("windows_",),
    "macos": ("macos.zip",),
    "ios": ("ios.zip",),
    "android": ("android_",),
    "web": ("web_",),
}


class RangeFile(io.RawIOBase):
    """A read-only, seekable view of a remote file, fetched in blocks with HTTP Range."""

    BLOCK = 1 << 20
    TRIES = 4

    def __init__(self, url: str) -> None:
        super().__init__()
        request = urllib.request.Request(url, method="HEAD")
        with urllib.request.urlopen(request, timeout=60) as response:
            self.url = response.geturl()  # after GitHub's redirect
            self.size = int(response.headers["Content-Length"])
        self.pos = 0
        self.cache: dict[int, bytes] = {}
        self.fetched = 0

    def readable(self) -> bool:
        return True

    def seekable(self) -> bool:
        return True

    def tell(self) -> int:
        return self.pos

    def seek(self, offset: int, whence: int = io.SEEK_SET) -> int:
        base = {io.SEEK_SET: 0, io.SEEK_CUR: self.pos, io.SEEK_END: self.size}[whence]
        self.pos = max(0, base + offset)
        return self.pos

    def _fetch(self, start: int, end: int) -> bytes:
        """One block. A template takes hundreds: one that stalls is asked for again."""
        request = urllib.request.Request(self.url, headers={"Range": f"bytes={start}-{end}"})
        for left in reversed(range(self.TRIES)):
            try:
                with urllib.request.urlopen(request, timeout=30) as response:
                    status = response.status
                    data = response.read() if status == 206 else b""
                if status != 206 or len(data) == end - start + 1:
                    break
                raise OSError(f"got {len(data)} of {end - start + 1} bytes")
            except (OSError, http.client.HTTPException) as error:
                if not left:
                    raise
                print(f"  block at {start}: {error}, trying again", flush=True)
                time.sleep(2)
        if status != 206:
            raise OSError(f"the server ignored the Range request (HTTP {status})")
        return data

    def _block(self, index: int) -> bytes:
        if index not in self.cache:
            start = index * self.BLOCK
            end = min(self.size, start + self.BLOCK) - 1
            data = self._fetch(start, end)
            self.fetched += len(data)
            if len(self.cache) > 64:  # bounded memory: a template is read front to back
                self.cache.clear()
            self.cache[index] = data
        return self.cache[index]

    def read(self, size: int = -1) -> bytes:
        if size < 0:
            size = self.size - self.pos
        size = min(size, self.size - self.pos)
        out = bytearray()
        while size > 0:
            index, offset = divmod(self.pos, self.BLOCK)
            chunk = self._block(index)[offset : offset + size]
            if not chunk:
                break
            out += chunk
            self.pos += len(chunk)
            size -= len(chunk)
        return bytes(out)

    def readinto(self, buffer: bytearray | memoryview) -> int:  # type: ignore[override]
        data = self.read(len(buffer))
        buffer[: len(data)] = data
        return len(data)


def templates_dir(version_folder: str) -> Path:
    """Where the Godot editor looks for export templates of one version (e.g. 4.8.stable)."""
    system = platform.system()
    if system == "Windows":
        base = Path(os.environ.get("APPDATA", Path.home() / "AppData" / "Roaming")) / "Godot"
    elif system == "Darwin":
        base = Path.home() / "Library" / "Application Support" / "Godot"
    else:
        base = Path(os.environ.get("XDG_DATA_HOME", Path.home() / ".local" / "share")) / "godot"
    return base / "export_templates" / version_folder


def release_tag(version_line: str) -> str:
    """Godot's version string to its godot-builds release tag.

    4.8.stable.official.6b1d9928d -> 4.8-stable, 4.8.rc3.official -> 4.8-rc3."""
    m = re.match(r"(\d+\.\d+(?:\.\d+)?)\.([a-z]+\d*)", version_line.strip())
    if not m:
        raise SystemExit(f"cannot read a Godot version from {version_line!r}")
    return f"{m.group(1)}-{m.group(2)}"


def wanted(name: str, platforms: list[str]) -> bool:
    base = name.rsplit("/", 1)[-1]
    return base == "version.txt" or any(base.startswith(p) for plat in platforms for p in PLATFORM_FILES[plat])


def install(tag: str, platforms: list[str]) -> Path:
    url = f"https://github.com/godotengine/godot-builds/releases/download/{tag}/Godot_v{tag}_export_templates.tpz"
    print(f"Reading the index of {url}")
    remote = RangeFile(url)
    with zipfile.ZipFile(io.BufferedReader(remote, buffer_size=RangeFile.BLOCK)) as archive:
        version_name = next((n for n in archive.namelist() if n.endswith("version.txt")), None)
        if version_name is None:
            raise SystemExit("no version.txt in the archive")
        folder = archive.read(version_name).decode().strip()
        dest = templates_dir(folder)
        dest.mkdir(parents=True, exist_ok=True)
        members = [i for i in archive.infolist() if not i.is_dir() and wanted(i.filename, platforms)]
        for info in members:
            target = dest / info.filename.rsplit("/", 1)[-1]
            if target.exists() and target.stat().st_size == info.file_size:
                print(f"  have {target.name}")
                continue
            print(f"  {target.name}  {info.file_size / 1e6:.1f} MB")
            with archive.open(info) as src, open(target, "wb") as out:
                while chunk := src.read(1 << 20):
                    out.write(chunk)
    print(f"Installed into {dest} ({remote.fetched / 1e6:.0f} MB downloaded of {remote.size / 1e6:.0f} MB)")
    return dest


def editor_version(godot: str) -> str:
    out = subprocess.run([godot, "--version"], capture_output=True, text=True, timeout=60).stdout
    return out.strip().splitlines()[-1] if out.strip() else ""


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("platforms", nargs="*", help=", ".join(PLATFORM_FILES))
    ap.add_argument("--godot", help="a release tag (4.8-stable) or a Godot binary (default: your configured Godot)")
    ap.add_argument("--list", action="store_true", help="show what each platform takes")
    args = ap.parse_args(argv)
    if args.list or not args.platforms:
        for plat, prefixes in PLATFORM_FILES.items():
            print(f"  {plat:8} templates/{', templates/'.join(p + ('*' if p.endswith('_') else '') for p in prefixes)}")
        return 0 if args.list else 2
    unknown = [p for p in args.platforms if p not in PLATFORM_FILES]
    if unknown:
        print(f"unknown platform(s): {', '.join(unknown)} (choose from {', '.join(PLATFORM_FILES)})")
        return 2
    source = args.godot
    if source and re.fullmatch(r"\d+\.\d+(\.\d+)?-[a-z]+\d*", source):
        tag = source
    else:
        from tools.run_tests import godot_binary

        binary = source or godot_binary()
        version = editor_version(binary)
        if not version:
            print(f"could not run {binary} --version")
            return 1
        tag = release_tag(version)
        if ".official." not in version + ".":
            print(f"note: {binary} is not an official build ({version}): using the {tag} templates")
    try:
        install(tag, args.platforms)
    except (OSError, http.client.HTTPException, zipfile.BadZipFile) as e:
        print(f"could not install the templates of {tag}: {e}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
