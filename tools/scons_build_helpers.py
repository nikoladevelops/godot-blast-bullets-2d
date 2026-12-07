import os
import sys
from pathlib import Path

from paths import get_plugin_dir

from tools.config_manager import config
from tools.git_helpers import (
    check_godot_cpp_submodule_initialized,
    initialize_current_submodule_version,
)
from tools.paths import BUILD_PROFILES_DIR


def find_sources(dirs: list[str], exts: list[str]) -> list[str]:
    """Recursively searches the specified directories for source files."""
    sources = []
    for d in dirs:
        for root, _, files in os.walk(d):
            for file in files:
                if any(file.endswith(ext) for ext in exts):
                    sources.append(os.path.join(root, file))
    return sources


def verify_godot_cpp_submodule() -> None:
    """Checks if godot-cpp submodule is ready; if not, triggers initialization via git_helpers."""
    if not check_godot_cpp_submodule_initialized():
        print("godot-cpp submodule is not initialized yet.")
        initialize_current_submodule_version()


def setup_build_environment(env, opts) -> None:
    """Configures build profiles and updates environment options."""
    selected_profile = config.getSelectedBuildProfile()
    if selected_profile != "none":
        env["build_profile"] = str(BUILD_PROFILES_DIR / selected_profile)
        print(f"Selected build profile: {selected_profile}\n")
    else:
        print("No selected build profile\n")

    opts.Update(env)
    _use_linux_arm32_cross_compiler(env)
    _hide_static_libstdcpp_symbols(env)


def _use_linux_arm32_cross_compiler(env) -> None:
    """Linux arm32 needs a 32-bit ARM compiler. godot-cpp adds no arm32 flags for
    Linux, so the host compiler of an arm64 machine silently built an arm64
    library named arm32 (32-bit ARM Godot cannot load it). Uses
    `<prefix>gcc` / `<prefix>g++` (LINUX_ARM32_CROSS_PREFIX, default
    arm-linux-gnueabihf-: Debian/Ubuntu `g++-arm-linux-gnueabihf`), unless the
    build machine itself is 32-bit ARM."""
    import platform as host
    import shutil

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


def _hide_static_libstdcpp_symbols(env) -> None:
    """Linux GCC: never export the statically linked libstdc++.

    godot-cpp links libstdc++ into the library (use_static_cpp). Exported, its
    GNU unique symbols (`std::string::_Rep::_S_empty_rep_storage`, shown by
    readelf as `<OS specific>: 10`) win the lookup under the OFFICIAL Godot
    binary (it bundles libstdc++ without exporting it): glibc then marks the
    library NODELETE, dlclose keeps it, and every exit reports Orphan
    StringName leaks. A distro Godot linked to the shared libstdc++ hides it.
    """
    from SCons.Script import ARGUMENTS

    platform = ARGUMENTS.get("platform", ARGUMENTS.get("p", ""))
    use_llvm = str(ARGUMENTS.get("use_llvm", "no")).lower() in ("yes", "true", "1")
    if sys.platform.startswith("linux") and platform in ("", "linux") and not use_llvm:
        env.Append(LINKFLAGS=["-Wl,--exclude-libs,ALL"])


def get_library_filename(env, libname: str, precision: str) -> str:
    """Computes standard library suffix and filename conventions based on platform/target."""
    arch_suffix = f".{env['arch']}" if env.get('arch') and env['arch'] != 'universal' else ''
    threads_val = str(env.get('threads', 'no')).strip().lower()
    threads_suffix = '.threads' if env['platform'] == 'web' and threads_val in ('yes', 'true') else ''

    suffix = f".{env['platform']}.{env['target']}{arch_suffix}{threads_suffix}.{precision}"
    return f"{env.subst('$SHLIBPREFIX')}{libname}{suffix}{env.subst('$SHLIBSUFFIX')}"


def get_target_install_dir(env) -> Path:
    """Resolves and ensures the active target project's installation directory exists."""
    install_dir = get_plugin_dir() / "bin" / env['platform']
    os.makedirs(str(install_dir), exist_ok=True)
    return install_dir
