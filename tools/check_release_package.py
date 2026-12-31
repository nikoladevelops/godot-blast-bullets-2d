"""Checks a packaged addon folder before it is zipped (used by the release workflow).

Usage: python3 tools/check_release_package.py addons/<plugin_name>

Every path the .gdextension manifest names ([libraries], [dependencies], [icons])
must exist inside the addon folder, the manifest must ship with reloadable = false
and no debug entry may point at a template_debug build (CI builds release only).
Every binary is read, not trusted by its name: its format and architecture match
the name (an "arm32" Linux build once was arm64), 64-bit Android libraries use
16 KB pages (Android 15 / Google Play), macOS is universal, Apple binaries carry an
@rpath install name and run on the oldest macOS / iOS the manifest's
compatibility_minimum Godot runs on (a build once required the CI machine's macOS
26), iOS frameworks state MinimumOSVersion, web libraries are side modules.
Exit 0 = ready to zip, 1 = broken package (every problem is listed).
Files a plugin made from the template should not ship as they are (the template's
README or Unlicense, a license that still names "Your Name") are reported as
warnings: they never fail the check.
"""

from __future__ import annotations

import plistlib
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from tools.apple_helpers import apple_min_versions, framework_plist_path
from tools.readme_links import relative_links

ELF_MACHINES = {3: "x86_32", 62: "x86_64", 40: "arm32", 183: "arm64", 243: "rv64"}
PE_MACHINES = {0x14C: "x86_32", 0x8664: "x86_64", 0xAA64: "arm64"}
MACHO_CPUS = {0x01000007: "x86_64", 0x0100000C: "arm64"}
ARCHES = ("x86_32", "x86_64", "arm32", "arm64", "rv64", "wasm32")

PATH_RE = re.compile(r'"(\./[^"]+|res://[^"]+)"')


def manifest_paths(text: str) -> list[tuple[str, str]]:
    section = ""
    found: list[tuple[str, str]] = []
    for raw in text.splitlines():
        line = raw.split(";", 1)[0].strip()
        if not line:
            continue
        if line.startswith("[") and "]" in line:
            section = line[1 : line.index("]")].strip().lower()
            continue
        if section in ("libraries", "dependencies", "icons"):
            for match in PATH_RE.finditer(line):
                entry = (section, match.group(1))
                if entry not in found:  # .debug and .release name the same build
                    found.append(entry)
    return found


def manifest_warnings(manifest: Path) -> list[str]:
    """[dependencies] paths that are also [libraries] paths. Godot exports every library and
    then every dependency again (gdextension_export_plugin.h, 4.3 to 4.7): an iOS app got the
    framework twice ("Skipping duplicate build file"). Templates before 2026-12 listed it."""
    try:
        entries = manifest_paths(manifest.read_text(encoding="utf-8"))
    except OSError:
        return []
    libraries = {path for section, path in entries if section == "libraries"}
    return [
        f"{manifest.name}: [dependencies] lists the plugin's own library {path} (Godot exports it from "
        "[libraries] already, so the iOS app gets it twice): remove that entry"
        for section, path in entries
        if section == "dependencies" and path in libraries
    ]


def unnamed_binaries(addon_dir: Path) -> list[str]:
    """Built libraries under bin/ that no manifest path names: Godot never loads them. A
    workflow from a newer template builds a platform an older manifest does not list yet."""
    manifests = sorted(addon_dir.glob("*.gdextension"))
    bin_dir = addon_dir / "bin"
    if len(manifests) != 1 or not bin_dir.is_dir():
        return []
    named = {
        (addon_dir / rel[2:]).resolve()
        for _, rel in manifest_paths(manifests[0].read_text(encoding="utf-8"))
        if rel.startswith("./")
    }
    notes: list[str] = []
    for path in sorted(bin_dir.rglob("*")):
        inside_bundle = any(p.suffix in (".framework", ".xcframework") for p in path.relative_to(bin_dir).parents)
        is_library = path.suffix in (".framework", ".xcframework") or (
            path.is_file() and path.suffix in (".so", ".dll", ".dylib", ".wasm")
        )
        if inside_bundle or not is_library:
            continue
        resolved = path.resolve()
        if resolved in named or any(n in resolved.parents for n in named):
            continue
        rel = path.relative_to(addon_dir).as_posix()
        platform = path.relative_to(bin_dir).parts[0]
        arch = arch_in_name(path.name)
        key = f"{platform}.release" + (".threads" if ".threads." in path.name else "")
        if arch and platform not in ("macos", "ios"):
            key += f".{arch}"
        notes.append(f'{rel} is built but the manifest never names it, so Godot never loads it: add {key} = "./{rel}"')
    return notes


# (file name prefix, text only the template's copy holds, what to do)
TEMPLATE_LEFTOVERS = (
    ("readme", "Godot++: C++ GDExtension Template", "is still the Godot++ template's README: write your plugin's own"),
    (
        "license",
        "This is free and unencumbered software released into the public domain",
        "is still the Godot++ template's license (the Unlicense): replace it with your plugin's license",
    ),
    ("license", "Your Name", 'still says "Your Name": put your name (or your team\'s) in it'),
)


def template_leftovers(folder: Path) -> list[str]:
    """README / LICENSE files in `folder` that are still the template's own text."""
    notes: list[str] = []
    for path in sorted(p for p in folder.iterdir() if p.is_file()) if folder.is_dir() else []:
        for prefix, marker, advice in TEMPLATE_LEFTOVERS:
            if path.name.lower().startswith(prefix):
                try:
                    text = path.read_text(encoding="utf-8", errors="replace")
                except OSError:
                    continue
                if marker in text:
                    notes.append(f"{path.name} {advice}")
    return notes


def dead_links(folder: Path) -> list[str]:
    """Links of a packaged README that only lead somewhere inside the repository."""
    return [
        f"{path.name}: {link} leads nowhere outside the repository (tools/readme_links.py)"
        for path in sorted(folder.glob("*"))
        if path.is_file() and path.name.lower().startswith("readme")
        for link in relative_links(path.read_text(encoding="utf-8", errors="replace"))
    ]


def print_warnings(notes: list[str], where: str) -> None:
    """One line per note; a GitHub Actions annotation on CI (shown on the run's summary)."""
    import os

    for note in notes:
        if os.environ.get("GITHUB_ACTIONS") == "true":
            print(f"::warning title=Release package::{where}: {note}")
        else:
            print(f"warning: {where}: {note}")


def check(addon_dir: Path) -> list[str]:
    problems: list[str] = []
    if not addon_dir.is_dir():
        return [f"addon folder not found: {addon_dir}"]
    manifests = sorted(addon_dir.glob("*.gdextension"))
    if len(manifests) != 1:
        return [f"expected exactly one .gdextension in {addon_dir}, found {len(manifests)}"]
    manifest = manifests[0]
    if manifest.stem != addon_dir.name:
        problems.append(f"manifest {manifest.name} does not match the addon folder {addon_dir.name}")
    text = manifest.read_text(encoding="utf-8")

    if not re.search(r"(?m)^\s*reloadable\s*=\s*false\s*$", text):
        problems.append("manifest must ship with reloadable = false")
    if "template_debug" in text:
        problems.append("manifest still names template_debug builds (CI ships release builds only)")

    paths = manifest_paths(text)
    if not any(section == "libraries" for section, _ in paths):
        problems.append("manifest lists no libraries")
    for section, rel in paths:
        if rel.startswith("res://"):
            problems.append(f"[{section}] {rel}: use a path relative to the manifest (./...)")
            continue
        target = (addon_dir / rel[2:]).resolve()
        if addon_dir.resolve() not in target.parents:
            problems.append(f"[{section}] {rel}: points outside the addon folder")
        elif not target.exists():
            problems.append(f"[{section}] {rel}: missing from the package")

    m = re.search(r'(?m)^\s*compatibility_minimum\s*=\s*"([^"]+)"', text)
    problems += check_binaries(addon_dir, m.group(1) if m else "")

    problems += dead_links(addon_dir)

    # Nothing but shipped files: build leftovers must not end up in the zip.
    for leftover in addon_dir.rglob("*"):
        if leftover.suffix.lower() in (".exp", ".lib", ".pdb", ".os", ".o", ".obj"):
            problems.append(f"build leftover in the package: {leftover.relative_to(addon_dir)}")
    return problems


def version_tuple(v: str) -> tuple[int, ...]:
    return tuple(int(x) for x in re.findall(r"\d+", v)[:3])


def arch_in_name(name: str) -> str | None:
    found = [a for a in ARCHES if f".{a}." in name or name.endswith(f".{a}")]
    return found[0] if found else None


def elf_info(b: bytes) -> tuple[str, int, int]:
    """(architecture, bits, largest LOAD alignment)."""
    is64 = b[4] == 2
    e = "<" if b[5] == 1 else ">"
    machine = struct.unpack_from(e + "H", b, 18)[0]
    if is64:
        phoff = struct.unpack_from(e + "Q", b, 32)[0]
        phentsize, phnum = struct.unpack_from(e + "HH", b, 54)
        align_at, fmt = 48, "Q"
    else:
        phoff = struct.unpack_from(e + "I", b, 28)[0]
        phentsize, phnum = struct.unpack_from(e + "HH", b, 42)
        align_at, fmt = 28, "I"
    aligns = [
        struct.unpack_from(e + fmt, b, phoff + i * phentsize + align_at)[0]
        for i in range(phnum)
        if struct.unpack_from(e + "I", b, phoff + i * phentsize)[0] == 1  # PT_LOAD
    ]
    return ELF_MACHINES.get(machine, f"machine {machine}"), 64 if is64 else 32, max(aligns, default=0)


def pe_arch(b: bytes) -> str:
    off = struct.unpack_from("<I", b, 0x3C)[0]
    if b[off : off + 4] != b"PE\0\0":
        return "not a PE file"
    machine = struct.unpack_from("<H", b, off + 4)[0]
    return PE_MACHINES.get(machine, f"machine {machine:#x}")


def macho_slices(b: bytes) -> list[dict[str, str]]:
    """One dict per architecture slice: arch, platform, minos, install name."""
    if struct.unpack_from(">I", b, 0)[0] == 0xCAFEBABE:
        count = struct.unpack_from(">I", b, 4)[0]
        bases = [struct.unpack_from(">IIIII", b, 8 + i * 20)[2] for i in range(count)]
    else:
        bases = [0]
    slices = []
    for base in bases:
        magic = struct.unpack_from("<I", b, base)[0]
        if magic != 0xFEEDFACF:
            slices.append({"arch": f"magic {magic:#x}"})
            continue
        cpu, _, _, ncmds = struct.unpack_from("<IIII", b, base + 4)
        info = {"arch": MACHO_CPUS.get(cpu, f"cpu {cpu:#x}")}
        off = base + 32
        for _ in range(ncmds):
            cmd, size = struct.unpack_from("<II", b, off)
            if cmd == 0xD:  # LC_ID_DYLIB
                name_off = struct.unpack_from("<I", b, off + 8)[0]
                info["id"] = b[off + name_off : off + size].split(b"\0")[0].decode()
            elif cmd == 0x32:  # LC_BUILD_VERSION
                plat, minos = struct.unpack_from("<II", b, off + 8)
                info["platform"] = {1: "macos", 2: "ios", 7: "ios-simulator"}.get(plat, str(plat))
                info["minos"] = f"{minos >> 16}.{(minos >> 8) & 255}"
            elif cmd in (0x24, 0x25):  # LC_VERSION_MIN_MACOSX / _IPHONEOS: targets below macOS 10.14 / iOS 12
                minos = struct.unpack_from("<I", b, off + 8)[0]
                info["platform"] = "macos" if cmd == 0x24 else "ios"
                info["minos"] = f"{minos >> 16}.{(minos >> 8) & 255}"
            off += size
        slices.append(info)
    return slices


def check_apple(rel: str, path: Path, platform: str, min_version: str, problems: list[str]) -> None:
    slices = macho_slices(path.read_bytes())
    arches = sorted(s["arch"] for s in slices)
    want = ["arm64", "x86_64"] if platform == "macos" else ["arm64"]
    if arches != want:
        problems.append(f"{rel}: architectures {arches}, expected {want}")
    for s in slices:
        if s.get("platform") != platform:
            problems.append(f"{rel} ({s['arch']}): built for {s.get('platform')}, expected {platform}")
        floor = min_version
        if platform == "macos" and s["arch"] == "arm64" and version_tuple(floor) < (11,):
            floor = "11.0"  # the first macOS on Apple Silicon
        if version_tuple(s.get("minos", "999")) > version_tuple(floor):
            problems.append(
                f"{rel} ({s['arch']}): needs {platform} {s.get('minos')}, but the manifest's Godot runs on {floor}"
            )
        if not s.get("id", "").startswith("@rpath/"):
            problems.append(
                f"{rel} ({s['arch']}): install name {s.get('id')!r}, expected @rpath/<name>.framework/<name>"
            )
    where = framework_plist_path(platform)
    plist_path = path.parent / where
    if not plist_path.is_file():
        problems.append(f"{rel}: no {where} in the framework (Godot's {platform} export reads it there)")
        return
    plist = plistlib.loads(plist_path.read_bytes())
    if plist.get("CFBundleExecutable") != path.name:
        problems.append(f"{rel}: Info.plist CFBundleExecutable is {plist.get('CFBundleExecutable')!r}")
    bundle_id = str(plist.get("CFBundleIdentifier", ""))
    if not re.fullmatch(r"[A-Za-z0-9.-]+", bundle_id):
        problems.append(
            f"{rel}: Info.plist CFBundleIdentifier {bundle_id!r} holds characters Apple refuses "
            "(only A-Z a-z 0-9 - .): Xcode rejects the app"
        )
    key = "LSMinimumSystemVersion" if platform == "macos" else "MinimumOSVersion"
    if plist.get(key) != min_version:
        problems.append(f"{rel}: Info.plist {key} is {plist.get(key)!r}, expected {min_version!r}")


def check_binaries(addon_dir: Path, godot_version: str) -> list[str]:
    problems: list[str] = []
    macos_min, ios_min = apple_min_versions(godot_version)
    bin_dir = addon_dir / "bin"
    for path in sorted(p for p in bin_dir.rglob("*") if p.is_file()) if bin_dir.is_dir() else []:
        rel = str(path.relative_to(addon_dir))
        platform = path.relative_to(bin_dir).parts[0]
        b = path.read_bytes()[:4]
        arch = arch_in_name(path.name)
        if path.suffix in (".so", ".dll", ".wasm") and arch is None:
            problems.append(f"{rel}: no architecture in the file name")
            continue
        if path.suffix == ".so":
            if b != b"\x7fELF":
                problems.append(f"{rel}: not an ELF library")
                continue
            got, bits, align = elf_info(path.read_bytes())
            if got != arch:
                problems.append(f"{rel}: built for {got} ({bits}-bit), named {arch}")
            if platform == "android" and bits == 64 and align < 16384:
                problems.append(f"{rel}: {align}-byte page alignment, Android 15 needs 16 KB")
        elif path.suffix == ".dll":
            got = pe_arch(path.read_bytes()) if b[:2] == b"MZ" else "not a PE file"
            if got != arch:
                problems.append(f"{rel}: built for {got}, named {arch}")
        elif path.suffix == ".wasm":
            data = path.read_bytes()[:256]
            if data[:4] != b"\0asm" or b"dylink.0" not in data:
                problems.append(f"{rel}: not a WebAssembly side module")
        elif platform in ("macos", "ios") and b in (b"\xca\xfe\xba\xbe", b"\xcf\xfa\xed\xfe"):
            check_apple(rel, path, platform, macos_min if platform == "macos" else ios_min, problems)
    return problems


def main(argv: list[str]) -> int:
    args = argv[1:]
    if len(args) != 1:
        print(__doc__ or "", file=sys.stderr)
        return 2
    addon_dir = Path(args[0])
    problems = check(addon_dir)
    if problems:
        print(f"Release package {addon_dir} is BROKEN:", file=sys.stderr)
        for problem in problems:
            print(f"  - {problem}", file=sys.stderr)
        return 1
    print(f"Release package {addon_dir} is complete: every manifest path exists.")
    notes = template_leftovers(addon_dir) + unnamed_binaries(addon_dir)
    for manifest in sorted(addon_dir.glob("*.gdextension")):
        notes += manifest_warnings(manifest)
    print_warnings(notes, str(addon_dir))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
