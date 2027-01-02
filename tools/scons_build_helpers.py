"""Shared SCons bits (sources, profile, lib filename). Run: imported by SConstruct."""

from __future__ import annotations

import sys
from pathlib import Path

# Bootstrap so absolute imports work whether run as `python tools/foo.py` or `python -m tools.foo`
if str(Path(__file__).resolve().parent.parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

import os
import platform
import re
import shutil
from collections.abc import Mapping
from typing import Any

from tools.config_manager import config
from tools.git_helpers import (
    check_godot_cpp_submodule_initialized,
    initialize_current_submodule_version,
)
from tools.fast_build import follow_files_named_by_macros
from tools.paths import BUILD_PROFILES_DIR, get_plugin_dir


def running_in_ci() -> bool:
    """True on CI runners (GitHub sets CI=true). CI=false / 0 / empty is a local build."""
    return os.environ.get("CI", "").strip().lower() not in ("", "0", "false", "no", "off")


def manifest_compatibility_minimum(manifest: Path | None = None) -> str:
    """compatibility_minimum of the plugin's .gdextension manifest ('' when unreadable)."""
    from tools.paths import get_gdextension_file_path

    path = manifest or get_gdextension_file_path()
    try:
        text = path.read_text(encoding="utf-8")
    except OSError:
        return ""
    m = re.search(r'(?m)^\s*compatibility_minimum\s*=\s*"([^"]+)"', text)
    return m.group(1) if m else ""


def check_manifest_matches_godot_version(godot_version: str, manifest: Path | None = None) -> None:
    """config.json's godotVersion and the manifest's compatibility_minimum must name the same
    Godot (major.minor): the build targets one, the package check and Godot read the other."""
    shipped = manifest_compatibility_minimum(manifest)
    if not godot_version or not shipped:
        return

    def major_minor(v: str) -> str:
        return ".".join(re.findall(r"\d+", v)[:2])

    if major_minor(godot_version) != major_minor(shipped):
        raise SystemExit(
            f"config.json targets Godot {godot_version}, but the .gdextension manifest says "
            f'compatibility_minimum = "{shipped}". Pick the version with setup.py > Change Godot '
            "Target Version (it updates both), or fix the one that is wrong."
        )


def find_sources(dirs: list[str], exts: list[str]) -> list[str]:
    """Collects source files, e.g. find_sources(['src'], ['.cpp']) -> ['src/a.cpp']. Case-insensitive."""
    sources: list[str] = []
    lowered_exts = tuple(e.lower() for e in exts)
    for d in dirs:
        dir_path = Path(d)
        # os.walk with followlinks=False: symlink loops can't hang us.
        try:
            if not dir_path.exists():
                print(f"Warning: source dir not found, skipping: {d}", file=sys.stderr)
                continue
        except OSError as e:
            print(f"Warning: cannot stat source dir {d}: {e}", file=sys.stderr)
            continue
        try:
            walker = os.walk(dir_path, followlinks=False)
        except OSError as e:
            print(f"Warning: cannot walk source dir {d}: {e}", file=sys.stderr)
            continue
        for root, _, files in walker:
            root_path = Path(root)
            for file in files:
                if file.lower().endswith(lowered_exts):
                    sources.append(str(root_path / file))
    # Sorted: the disk's own order differs per checkout, and with it the library's bytes.
    return sorted(sources)


def verify_godot_cpp_submodule() -> None:
    """Checks if godot-cpp submodule is ready; if not, triggers initialization via git_helpers."""
    if not check_godot_cpp_submodule_initialized():
        print("godot-cpp submodule is not initialized yet.")
        initialize_current_submodule_version()
    from SCons.Script import ARGUMENTS  # only there while scons runs

    fit_bindings_to_target(ARGUMENTS)


# godot-cpp writes the sizes of the target into the headers it generates: a text is 8 bytes on a
# 64-bit target, 4 on a 32-bit one (web, arm32, x86_32). It has one folder for them, godot-cpp/gen,
# and keeps it for the next build, whatever that is for.
GODOT_CPP = Path(__file__).resolve().parent.parent / "godot-cpp"
ASIDE = Path(__file__).resolve().parent.parent / "gen"


def target_bits(arguments: Mapping[str, str]) -> int:
    """32 or 64, from the arguments scons was called with (none: this computer)."""
    arch = arguments.get("arch", "")
    if not arch and arguments.get("platform") == "web":
        arch = "wasm32"
    return 32 if "32" in (arch or platform.machine().replace("i686", "x86_32").replace("i386", "x86_32")) else 64


def generated_for(gen: Path) -> tuple[int, str]:
    """The width and the Godot version ("4.8") a folder of generated bindings is for; (0, "") = none."""
    try:
        size = re.search(r"STRING_SIZE = (\d+)", (gen / "include/godot_cpp/variant/string.hpp").read_text(encoding="utf-8"))
        text = (gen / "include/godot_cpp/core/version.hpp").read_text(encoding="utf-8")
    except OSError:
        return 0, ""
    version = re.findall(r"GODOT_VERSION_(?:MAJOR|MINOR) (\d+)", text)
    return (int(size[1]) * 8 if size else 0), ".".join(version)


def fit_bindings_to_target(arguments: Mapping[str, str], godot_cpp: Path = GODOT_CPP, aside: Path = ASIDE) -> bool:
    """Puts bindings generated for another width aside, with the objects built from them, and the
    ones for this width back. None there, or older than godot-cpp: it generates them.

    Without this a web library built after a Linux one in the same folder steps 8 bytes through
    lists whose texts are 4 apart, and crashes ("memory access out of bounds")."""
    gen = godot_cpp / "gen"
    bits, wanted = generated_for(gen)[0], target_bits(arguments)
    if bits in (0, wanted):
        return False
    aside.mkdir(parents=True, exist_ok=True)
    away, back = aside / f"godot-cpp-{bits}", aside / f"godot-cpp-{wanted}"
    shutil.rmtree(away, ignore_errors=True)
    gen.rename(away)
    sources = [godot_cpp / "binding_generator.py", godot_cpp / "make_interface_header.py", *godot_cpp.glob("gdextension/*.json")]
    newest = max((f.stat().st_mtime for f in sources if f.is_file()), default=0.0)
    made = back / "include/godot_cpp/variant/string.hpp"
    version = arguments.get("api_version", "")
    if generated_for(back) == (wanted, version or generated_for(back)[1]) and made.stat().st_mtime >= newest:
        back.rename(gen)
        print(f"godot-cpp's bindings: {bits} bit put aside, {wanted} bit back.")
    else:
        shutil.rmtree(back, ignore_errors=True)
        print(f"godot-cpp's bindings: {bits} bit put aside, {wanted} bit will be generated.")
    return True


def setup_build_environment(env: Any, opts: Any) -> bool:
    """Configures build profiles and updates environment options. Returns True for the fast
    debug build (fast_build=yes, passed by tools/compile_debug_build.py: tools/fast_build.py)."""
    follow_files_named_by_macros()
    selected_profile = config.getSelectedBuildProfile()
    if selected_profile != "none":
        # Guard traversal + missing file: fail fast with clear message instead of
        # obscure SCons error deep inside godot-cpp.
        profile_name = Path(selected_profile).name
        if profile_name != selected_profile or ".." in selected_profile.replace("\\", "/").split("/"):
            raise ValueError(f"Invalid build profile name (no paths/traversal allowed): {selected_profile!r}")
        profile_path = BUILD_PROFILES_DIR / profile_name
        if not profile_path.is_file():
            raise FileNotFoundError(
                f"Selected build profile not found: {profile_path}. Choose one via setup.py > Select Build Profile."
            )
        env["build_profile"] = str(profile_path)
        print(f"Selected build profile: {profile_name}\n")
    else:
        print("No selected build profile\n")

    opts.Update(env)
    _use_linux_arm32_cross_compiler(env)
    fast = _use_fast_linker(env)
    _hide_static_libstdcpp_symbols(env)
    _let_macos_unload_the_library(env)
    return fast


def _use_fast_linker(env: Any) -> bool:
    """fast_build=yes: our own argument, taken out before godot-cpp warns about it."""
    from SCons.Script import ARGUMENTS

    if str(ARGUMENTS.pop("fast_build", "no")).lower() not in ("yes", "true", "1"):
        return False
    env.Append(LINKFLAGS=["-fuse-ld=lld"])
    return True


def _use_linux_arm32_cross_compiler(env: Any) -> None:
    """Linux arm32 needs a 32-bit ARM compiler. godot-cpp adds no arm32 flags for
    Linux, so the host compiler of an arm64 machine silently built an arm64
    library named arm32 (32-bit ARM Godot cannot load it). Uses
    `<prefix>gcc` / `<prefix>g++` (LINUX_ARM32_CROSS_PREFIX, default
    arm-linux-gnueabihf-: Debian/Ubuntu `g++-arm-linux-gnueabihf`), unless the
    build machine itself is 32-bit ARM."""
    import platform as host

    from SCons.Script import ARGUMENTS

    if ARGUMENTS.get("platform", ARGUMENTS.get("p", "")) != "linux" or ARGUMENTS.get("arch", "") != "arm32":
        return
    if host.machine().lower() in ("armv7l", "armv7", "armv8l", "armhf", "arm"):
        return  # a 32-bit ARM machine builds natively
    prefix = os.environ.get("LINUX_ARM32_CROSS_PREFIX", "arm-linux-gnueabihf-")
    if shutil.which(f"{prefix}g++") is None:
        raise SystemExit(
            f"Linux arm32 builds need a 32-bit ARM cross compiler: {prefix}g++ was not found.\n"
            "Debian/Ubuntu: sudo apt-get install g++-arm-linux-gnueabihf "
            "(or set LINUX_ARM32_CROSS_PREFIX to your toolchain's prefix)."
        )
    env["CC"] = f"{prefix}gcc"
    env["CXX"] = f"{prefix}g++"
    env["AR"] = f"{prefix}ar"
    env["RANLIB"] = f"{prefix}ranlib"
    print(f"Linux arm32: cross compiling with {prefix}g++")


def _hide_static_libstdcpp_symbols(env: Any) -> None:
    """Linux: never export the statically linked libstdc++.

    godot-cpp links libstdc++ into the library (use_static_cpp). Exported, its
    GNU unique symbols (`std::string::_Rep::_S_empty_rep_storage`, shown by
    `readelf --dyn-syms` as `<OS specific>: 10`) win the lookup under the
    OFFICIAL Godot binary (it bundles libstdc++ without exporting it): glibc
    then marks the library NODELETE, dlclose keeps it, its statics outlive
    Godot's StringName table and every exit reports Orphan StringName leaks.
    A distro Godot linked to the shared libstdc++ hides it. (Found in
    BlastBullets2D; CI checks it with readelf.)

    Our own objects get them too: GCC makes every static of an inline or template
    function unique (std::to_string's digit table with GCC 11). -fno-gnu-unique, a
    flag of GCC only, also at the link: with LTO the code is generated there.
    """
    from SCons.Script import ARGUMENTS

    platform = ARGUMENTS.get("platform", ARGUMENTS.get("p", ""))
    if sys.platform.startswith("linux") and platform in ("", "linux"):
        # Decided per command: godot-cpp picks the compiler (use_llvm) after this.
        gcc_only = "${'' if 'clang' in str(CXX) else '-fno-gnu-unique'}"
        env.Append(CXXFLAGS=[gcc_only], LINKFLAGS=["-Wl,--exclude-libs,ALL", gcc_only])


def _let_macos_unload_the_library(env: Any) -> None:
    """macOS: dlclose keeps a library that has a thread_local for ever, so its statics outlive
    Godot's StringName table and every exit reports Orphan StringName leaks. godot-cpp has one
    unless it is built for hot reload (wrapped.hpp), which on macOS changes nothing else for a
    library with reloadable = false. Our own code: no thread_local on macOS (portability check)."""
    from SCons.Script import ARGUMENTS

    platform = ARGUMENTS.get("platform", ARGUMENTS.get("p", ""))
    if platform == "macos" or (platform == "" and sys.platform == "darwin"):
        env["use_hot_reload"] = True


def get_library_filename(env: Any, libname: str, precision: str) -> str:
    """Computes standard library suffix and filename conventions based on platform/target."""
    try:
        platform = env["platform"]
        target = env["target"]
    except KeyError as e:
        raise ValueError(f"SCons environment is missing required key {e}. Did godot-cpp SConstruct load?") from e
    arch_suffix = f".{env['arch']}" if env.get("arch") and env["arch"] != "universal" else ""
    # Default 'yes' matches godot-cpp BoolVariable threads default True; only Web uses suffix.
    threads_val = str(env.get("threads", "yes")).strip().lower()
    threads_suffix = ".threads" if platform == "web" and threads_val in ("yes", "true", "1", "on") else ""

    suffix = f".{platform}.{target}{arch_suffix}{threads_suffix}.{precision}"
    return f"{env.subst('$SHLIBPREFIX')}{libname}{suffix}{env.subst('$SHLIBSUFFIX')}"


def install_target_project() -> Path | None:
    """The Godot project the build installs into, or None when the configured folder holds no
    project.godot (renamed, moved, never created, or a path from another machine): the build
    then stays in bin/ instead of creating a stray <folder>/addons/<plugin>/ tree."""
    project_dir = get_plugin_dir().parent.parent
    return project_dir if (project_dir / "project.godot").is_file() else None


def get_target_install_dir(env: Any) -> Path:
    """Resolves and ensures the active target project's installation directory exists."""
    install_dir = get_plugin_dir() / "bin" / str(env["platform"])
    try:
        install_dir.mkdir(parents=True, exist_ok=True)
    except OSError as e:
        raise OSError(f"Could not create install dir {install_dir}: {e}. Check drive/permissions.") from e
    if not install_dir.is_dir():
        raise OSError(f"Install dir is not a directory after mkdir: {install_dir}")
    return install_dir
