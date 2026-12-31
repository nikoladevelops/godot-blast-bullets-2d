"""macOS framework / iOS xcframework assembly for SCons. Run: imported by SConstruct."""

from __future__ import annotations

import re
import shutil
import subprocess
import sys
from functools import partial
from pathlib import Path
from typing import Any
from xml.sax.saxutils import escape as _xml_escape

# Bootstrap so absolute imports work whether run as module or via SConstruct
if str(Path(__file__).resolve().parent.parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

from tools.godot_versions import ROWS  # noqa: E402

# ---- This project: the version its Apple frameworks state (Info.plist; three numbers)
BUNDLE_VERSION = "5.0.0"
# ---- End of this project


def _plist_escape(value: str) -> str:
    """Escape user-controlled strings for Info.plist XML content."""
    return _xml_escape(value, {'"': "&quot;"})


# The oldest macOS / iOS each Godot version runs on: (macOS, iOS), the macos_min / ios_min
# columns of THE version table (tools/godot_versions.py, with its sources). macOS lists the
# x86_64 minimum: a universal build passes it to both slices and the linker raises the arm64
# slice to 11.0 by itself. Without a target the build takes the SDK version of the build
# machine (macos-latest: 26.0), and Godot refuses the library on every older macOS.
APPLE_MIN_FOR_GODOT: dict[str, tuple[str, str]] = {row.godot: (row.macos_min, row.ios_min) for row in ROWS}


def apple_min_versions(godot_version: str) -> tuple[str, str]:
    """(macOS, iOS) minimum for Godot `major.minor`; a newer Godot takes the newest row."""
    m = re.match(r"(\d+)\.(\d+)", godot_version or "")
    key = f"{m.group(1)}.{m.group(2)}" if m else ""
    if key in APPLE_MIN_FOR_GODOT:
        return APPLE_MIN_FOR_GODOT[key]
    newest = max(APPLE_MIN_FOR_GODOT, key=lambda v: tuple(int(x) for x in v.split(".")))
    return APPLE_MIN_FOR_GODOT[newest]


def framework_install_name(framework_binary: str) -> str:
    """The install name of an embedded framework: what an app links against and
    dyld resolves at launch (Godot's iOS export embeds a .framework as is)."""
    return f"@rpath/{framework_binary}.framework/{framework_binary}"


def apple_bundle_identifier(prefix: str, libname: str) -> str:
    """`prefix.libname` with every character Apple refuses in a bundle identifier (anything
    but A-Z, a-z, 0-9, "-" and ".") turned into "-", the rule Godot's own exports use.
    Xcode rejects an app whose framework says `com.gdextension.plugin_name` (the underscore)."""
    return re.sub(r"[^A-Za-z0-9.-]", "-", f"{prefix}.{libname}")


def framework_plist_path(platform: str) -> str:
    """Where a framework's Info.plist goes: `Resources/Info.plist` in a macOS framework (the
    only place Godot's macOS export reads it), next to the binary in an iOS one."""
    return "Resources/Info.plist" if platform == "macos" else "Info.plist"


def generate_info_plist(
    libname: str, platform: str, target: str, precision: str, bundle_id_prefix: str, min_version: str = ""
) -> str:
    """Generates the Info.plist content XML string for macOS frameworks or iOS xcframeworks."""
    if not target:
        raise ValueError("The build target (template_debug/template_release) must be specified.")

    framework_name = _plist_escape(f"lib{libname}.{platform}.{target}.{precision}")
    bundle_id = _plist_escape(apple_bundle_identifier(bundle_id_prefix, libname))

    if platform == "macos":
        supported_platform = "MacOSX"
        min_key = "LSMinimumSystemVersion"
        min_version = _plist_escape(min_version or APPLE_MIN_FOR_GODOT[ROWS[0].godot][0])
    else:  # ios: an iOS framework states MinimumOSVersion (App Store validation)
        supported_platform = "iPhoneOS"
        min_key = "MinimumOSVersion"
        min_version = _plist_escape(min_version or APPLE_MIN_FOR_GODOT[ROWS[0].godot][1])

    return f"""<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>{framework_name}</string>
    <key>CFBundleIdentifier</key>
    <string>{bundle_id}</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>{framework_name}</string>
    <key>CFBundlePackageType</key>
    <string>FMWK</string>
    <key>CFBundleShortVersionString</key>
    <string>{BUNDLE_VERSION}</string>
    <key>CFBundleSupportedPlatforms</key>
    <array>
        <string>{supported_platform}</string>
    </array>
    <key>CFBundleVersion</key>
    <string>{BUNDLE_VERSION}</string>
    <key>{min_key}</key>
    <string>{min_version}</string>
</dict>
</plist>"""


def write_info_plist(target_nodes: Any, source_nodes: Any, env: Any, plist_content: str) -> None:
    """SCons command callback wrapper to write the plist content to disk."""
    _ = source_nodes
    _ = env
    dest = Path(str(target_nodes[0].abspath))
    try:
        dest.parent.mkdir(parents=True, exist_ok=True)
        # Atomic write: tmp + replace so interrupted builds never leave half plist.
        tmp = dest.with_suffix(dest.suffix + ".tmp")
        tmp.write_text(plist_content, encoding="utf-8")
        tmp.replace(dest)
    except OSError as e:
        raise RuntimeError(f"Could not write Info.plist to {dest}: {e}") from e


def _remove_path_best_effort(path: Path) -> None:
    try:
        if path.is_symlink() or path.is_file():
            path.unlink(missing_ok=True)
        elif path.is_dir():
            shutil.rmtree(path, ignore_errors=False)
    except OSError:
        # Best-effort: temp artifacts may be locked; SCons will overwrite next build.
        pass


def _assemble_macos_framework(target: Any, source: Any, env: Any) -> None:
    """Assemble macOS .framework from temp SharedLibrary without shell commands."""
    _ = env
    src = Path(str(source[0].abspath))
    dst = Path(str(target[0].abspath))
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(str(src), str(dst))
    # Remove intermediate temp dylib next to bin/macos/ (best-effort, may be locked on Windows).
    _remove_path_best_effort(src)


def _assemble_ios_framework_binary(target: Any, source: Any, env: Any) -> None:
    """Copy temp dylib into temp .framework folder (pre-xcframework step)."""
    _ = env
    src = Path(str(source[0].abspath))
    dst = Path(str(target[0].abspath))
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(str(src), str(dst))
    # Remove intermediate temp dylib like macOS does, so bin/ios/ doesn't ship strays.
    _remove_path_best_effort(src)


def _create_xcframework(target: Any, source: Any, env: Any) -> None:
    """Run xcodebuild -create-xcframework without shell (handles spaces in paths)."""
    _ = env
    _ = source
    # SCons passes target as Node list; resolve absolute paths.
    output = Path(str(target[0].abspath))
    # The temp framework dir is the parent of the framework binary target.
    # We recover it from the source node (temp_framework binary inside temp_fw_dir).
    framework_binary = Path(str(source[0].abspath)) if source else None
    if framework_binary is None:
        raise RuntimeError("xcframework step missing source framework binary.")
    temp_fw_dir = framework_binary.parent

    xcodebuild = shutil.which("xcodebuild")
    if xcodebuild is None:
        raise RuntimeError(
            "xcodebuild not found. iOS xcframework builds require macOS with Xcode. "
            "Use GitHub Actions (macos-latest) for iOS, or build locally on a Mac."
        )
    # Remove previous output first (xcodebuild refuses to overwrite).
    _remove_path_best_effort(output)
    cmd = [xcodebuild, "-create-xcframework", "-framework", str(temp_fw_dir), "-output", str(output)]
    try:
        proc = subprocess.run(cmd, check=False, capture_output=True, text=True, encoding="utf-8", errors="replace")
    except OSError as e:
        raise RuntimeError(f"Could not launch xcodebuild: {e}") from e
    if proc.returncode != 0:
        raise RuntimeError(f"xcodebuild -create-xcframework failed:\n{proc.stdout}\n{proc.stderr}")
    # Cleanup temp framework dir + intermediate dylib (best-effort).
    _remove_path_best_effort(temp_fw_dir)


def _write_plist_with_content(target: Any, source: Any, env: Any, content: str = "") -> None:
    """Top-level SCons action (picklable for -j parallel builds).

    Lambdas capturing plist_content break SCons parallel/cache pickling;
    functools.partial() of this function does not. SCons calls an action with the
    keywords target=, source= and env=, so those names are part of the contract.
    """
    write_info_plist(target, source, env, content)


def build_apple_framework(
    env: Any,
    libname: str,
    lib_filename: str,
    precision: str,
    bundle_id_prefix: str,
    sources: list[Any],
    build_target: str,
) -> tuple[Any, Any]:
    """Builds the macOS .framework or iOS .xcframework. No shell strings, so spaces in paths are fine."""
    if not build_target:
        raise ValueError("The build target parameter is required.")

    platform = env["platform"]
    # Use File/Dir nodes (not f-strings with /) so SCons handles separators.
    framework_binary = f"lib{libname}.{platform}.{build_target}.{precision}"
    temp_lib = env.SharedLibrary(
        env.File(f"bin/{platform}/{lib_filename}").path,
        source=sources,
        LINKFLAGS=env["LINKFLAGS"] + [f"-Wl,-install_name,{framework_install_name(framework_binary)}"],
    )
    min_version = env["macos_deployment_target"] if platform == "macos" else env["ios_min_version"]

    if platform == "macos":
        if env.get("arch") != "universal":
            raise ValueError(
                f"macOS framework builds require arch=universal, got {env.get('arch')!r}. "
                "SConstruct normalizes this before filenames are computed."
            )
        framework_name = f"lib{libname}.macos.{build_target}.{precision}.framework"
        framework_binary = f"lib{libname}.macos.{build_target}.{precision}"
        framework_dir = f"bin/{platform}/{framework_name}"
        plist_file = f"{framework_dir}/{framework_plist_path('macos')}"

        plist_content = generate_info_plist(libname, "macos", build_target, precision, bundle_id_prefix, min_version)
        plist_target = env.Command(
            plist_file,
            [],
            partial(_write_plist_with_content, content=plist_content),
        )
        library = env.Command(
            f"{framework_dir}/{framework_binary}",
            temp_lib,
            _assemble_macos_framework,
        )
        # Never from the SCons cache: a cache hit restores the target without running
        # the action, so the temp library stayed in bin/ and shipped in the zip.
        env.NoCache(library)
        env.Depends(library, plist_target)
        return library, framework_dir

    else:  # ios
        if not env.get("arch"):
            raise ValueError("iOS builds require arch to be set (SConstruct defaults to arm64).")
        temp_fw_name = f"lib{libname}.ios.{build_target}.{precision}.framework"
        framework_binary = f"lib{libname}.ios.{build_target}.{precision}"
        framework_name = f"lib{libname}.ios.{build_target}.{precision}.xcframework"
        temp_fw_dir = f"bin/{platform}/{temp_fw_name}"
        plist_file = f"{temp_fw_dir}/{framework_plist_path('ios')}"

        plist_content = generate_info_plist(libname, "ios", build_target, precision, bundle_id_prefix, min_version)
        plist_target = env.Command(
            plist_file,
            [],
            partial(_write_plist_with_content, content=plist_content),
        )
        temp_framework = env.Command(
            f"{temp_fw_dir}/{framework_binary}",
            temp_lib,
            _assemble_ios_framework_binary,
        )
        env.Depends(temp_framework, plist_target)
        library = env.Command(
            f"bin/{platform}/{framework_name}",
            temp_framework,
            _create_xcframework,
        )
        # Never from the SCons cache: a cache hit restores the target without running
        # the action, so the temp library stayed in bin/ and shipped in the zip.
        env.NoCache(temp_framework, library)
        return library, f"bin/{platform}/{framework_name}"
