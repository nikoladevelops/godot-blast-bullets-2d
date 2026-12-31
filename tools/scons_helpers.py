import os
import subprocess
import sys
from typing import Literal

from config_manager import config
from fast_build import (
    build_cache_dir,
    build_inputs,
    cache_limit_bytes,
    fast_build_wanted,
    forget_last_build,
    nothing_to_build,
    plain_compile_commands,
    prune_shared_cache,
    remember_build,
    shared_cache_dir,
)
from paths import PROJECT_ROOT, TOOLS_DIR, get_plugin_dir

BuildTarget = Literal["template_debug", "template_release"]


def is_noninteractive() -> bool:
    """True when GODOTPP_NONINTERACTIVE=1 (CI, scripts, AI agents) or when nobody can
    type an answer (stdin is no terminal): prompts are skipped, the screen is not
    cleared, and failures exit with a non-zero code."""
    if sys.stdin is None or not sys.stdin.isatty():
        return True
    return os.environ.get("GODOTPP_NONINTERACTIVE", "") not in ("", "0", "false", "no")


def pause(message: str = "\nPress Enter to continue...") -> None:
    """input() that is a no-op in non-interactive mode."""
    if not is_noninteractive():
        input(message)


def run_tool_script(script_filename, args=()):
    """Run a script from the tools folder (with optional arguments) and handle errors/output."""
    script_path = TOOLS_DIR / script_filename
    result = subprocess.run([sys.executable, script_path, *args], check=False)

    if result.returncode != 0:
        print(result.stderr or "An error occurred.")
        pause("Press Enter to continue...")
    return result.returncode

def clear_screen() -> None:
    """Clear the terminal screen cross-platform using subprocess."""
    if is_noninteractive():
        return
    cmd = "cls" if os.name == "nt" else "clear"
    subprocess.run([cmd], check=False)

# Written only after a SUCCESSFUL build. tools/run_tests.py and
# tools/api_snapshot.py refuse to run while any source is newer than it, so a
# failed build can never be tested against the previous library (the objects
# that did compile before the error would otherwise look up to date).
BUILD_STAMP = os.path.join(str(PROJECT_ROOT), "test_project", "addons", "blastbullets2d", "bin", ".build_stamp")


def compiled_anything(lines: list) -> bool:
    return any(line.startswith("Compiling") for line in lines)


def write_build_stamp(target: str, compiler: str = "default") -> None:
    os.makedirs(os.path.dirname(BUILD_STAMP), exist_ok=True)
    with open(BUILD_STAMP, "w", encoding="utf-8") as handle:
        handle.write(f"{target}\ncompiler {compiler}\n")


def after_build() -> None:
    from update_shaders import sync_shaders
    sync_shaders()
    # Keep every extra project (a game, a demo) on this build too.
    from sync_project_folders import sync_extra_project_folders
    sync_extra_project_folders()


def run_scons_build(target: BuildTarget) -> None:
    """
    Executes SCons build targeting a specific build profile (template_debug or template_release)
    and streams output in real-time.
    """
    godot_version = config.getGodotVersion()
    # GODOTPP_DEBUG_SYMBOLS=yes|no overrides tools/config.json for one build (the
    # editors' "Build: Debug With Debug Symbols" button), without changing the config.
    debug_symbols = os.environ.get("GODOTPP_DEBUG_SYMBOLS", "").strip().lower() or config.getDebugSymbols()
    if debug_symbols not in ("yes", "no"):
        print(f"GODOTPP_DEBUG_SYMBOLS must be yes or no, got {debug_symbols!r}", file=sys.stderr)
        sys.exit(1)

    # Only apply LTO for template_release builds.
    # Debug builds MUST use lto=none for fast compilation and debugging.
    if target == "template_debug":
        lto_mode = "none"
    else:
        lto_mode = config.getLtoMode()

    if not godot_version:
        print("Error: No Godot version set in config.json.")
        pause()
        sys.exit(1)

    scons_args = [
        "scons",
        f"target={target}",
        "compiledb=yes",
        f"api_version={godot_version}",
        f"lto={lto_mode}",
        f"debug_symbols={debug_symbols}",
        # Always compare contents: SCons trusts the time of a file older than two days, and a
        # copy that keeps times (rsync -a, cp -p, an unpacked archive) then builds a stale library.
        "--max-drift=-1",
    ]
    # Clang, lld and precompiled headers where they are installed (GODOTPP_COMPILER=gcc: never)
    fast = target == "template_debug" and fast_build_wanted()
    if fast:
        scons_args += ["fast_build=yes", "use_llvm=yes"]
    env = dict(os.environ)
    # godot-cpp writes Python's hash() of the class reference into the library: without a fixed
    # seed the same sources give another library every time.
    env.setdefault("PYTHONHASHSEED", "0")
    host = "windows" if sys.platform.startswith("win") else "macos" if sys.platform == "darwin" else "linux"
    cache = build_cache_dir(host, debug_symbols == "yes")
    if cache is not None:
        cache.parent.mkdir(parents=True, exist_ok=True)
        env["SCONS_CACHE"] = str(cache)

    mode_label = "Debug" if target == "template_debug" else "Release"

    print(f"Starting {mode_label} compilation targeting Godot API version {godot_version}...")
    print(f"Debug Symbols: {debug_symbols.upper()}")
    if target == "template_debug" and config.getLtoMode() != "none":
        print("Note: LTO is automatically disabled for Debug builds to ensure fast compilation.")
    else:
        print(f"LTO Optimization Mode: {lto_mode}")

    print(f"Compiler: {'Clang with precompiled headers (GODOTPP_COMPILER=gcc for the shipped one)' if fast else 'the default of the platform'}")
    print(f"Shared cache: {cache or 'off'}")
    print(f"Executing: {' '.join(scons_args)}\n" + "-" * 50 + "\n")

    inputs = build_inputs(scons_args, env)
    if nothing_to_build(inputs, get_plugin_dir()):
        print(f"Nothing changed since the last build ({mode_label} Build): it is up to date.")
        write_build_stamp(target, "clang" if fast else "default")
        after_build()
        pause()
        return
    forget_last_build()

    succeeded = False
    try:
        process = subprocess.Popen(
            scons_args,
            stdout=subprocess.PIPE,
            # Merged into stdout and streamed live: a separate stderr pipe
            # that is only drained after exit deadlocks as soon as scons
            # writes more than one pipe buffer of errors (a large compile
            # error then looked like a silent hang).
            stderr=subprocess.STDOUT,
            text=True,
            cwd=str(PROJECT_ROOT),
            env=env,
        )

        stdout_lines = []
        stderr_lines = []

        if process.stdout is not None:
            while True:
                output = process.stdout.readline()
                if output:
                    print(output, end="")
                    stdout_lines.append(output)
                elif process.poll() is not None:
                    break

        remaining_out, remaining_err = process.communicate()
        if remaining_out:
            print(remaining_out, end="")
            stdout_lines.append(remaining_out)
        if remaining_err:
            stderr_lines.append(remaining_err)

        if process.returncode == 0:
            succeeded = True
            write_build_stamp(target, "clang" if fast else "default")
            plain_compile_commands(PROJECT_ROOT / "compile_commands.json")
            shared = shared_cache_dir()
            if cache and shared and not os.environ.get("SCONS_CACHE") and compiled_anything(stdout_lines):
                prune_shared_cache(shared, cache_limit_bytes())
            print("\n" + "=" * 50)
            print(f"Compilation finished successfully ({mode_label} Build).")
            print(f"Target API: Godot {godot_version} | LTO: {lto_mode} | Debug Symbols: {debug_symbols}")
            print(f"A {mode_label.lower()} build was added to the bin/ folder.")
            print("The compile_commands.json file was also updated for IDE IntelliSense support.")
            after_build()
            remember_build(inputs, get_plugin_dir())
        else:
            print("\n" + "=" * 50)
            print(f"Compilation FAILED ({mode_label} Build):")
            errors = [line for line in stdout_lines if "error" in line.lower()]
            print("".join(errors).strip() or "".join(stdout_lines[-40:]).strip() or "Unknown error occurred.")

    except FileNotFoundError:
        print("Error: 'scons' command not found. Make sure SCons is installed and available in your PATH.")
    except (subprocess.SubprocessError, OSError) as e:
        print(f"An unexpected execution error occurred: {e}")

    pause()
    if not succeeded and is_noninteractive():
        sys.exit(1)

def run_scons_clean() -> None:
    """
    Executes SCons clean command (scons -c) to remove build artifacts and streams output in real-time.
    """

    scons_args = [
        "scons",
        "-c",
    ]

    print("Starting SCons clean process")
    print(f"Executing: {' '.join(scons_args)}\n" + "-" * 50 + "\n")

    try:
        process = subprocess.Popen(
            scons_args,
            stdout=subprocess.PIPE,
            # Merged into stdout and streamed live: a separate stderr pipe
            # that is only drained after exit deadlocks as soon as scons
            # writes more than one pipe buffer of errors (a large compile
            # error then looked like a silent hang).
            stderr=subprocess.STDOUT,
            text=True,
            cwd=str(PROJECT_ROOT)
        )

        stdout_lines = []
        stderr_lines = []

        if process.stdout is not None:
            while True:
                output = process.stdout.readline()
                if output:
                    print(output, end="")
                    stdout_lines.append(output)
                elif process.poll() is not None:
                    break

        remaining_out, remaining_err = process.communicate()
        if remaining_out:
            print(remaining_out, end="")
            stdout_lines.append(remaining_out)
        if remaining_err:
            stderr_lines.append(remaining_err)

        if process.returncode == 0:
            print("\n" + "=" * 50)
            print("SCons clean finished successfully.")
            print("All built targets and generated artifacts mapped by SCons have been cleared.")
        else:
            print("\n" + "=" * 50)
            print("SCons clean FAILED:")
            print("".join(stdout_lines[-40:]).strip() or "Unknown error occurred.")

    except FileNotFoundError:
        print("Error: 'scons' command not found. Make sure SCons is installed and available in your PATH.")
    except (subprocess.SubprocessError, OSError) as e:
        print(f"An unexpected execution error occurred: {e}")
