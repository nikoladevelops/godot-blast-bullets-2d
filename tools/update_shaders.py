#!/usr/bin/env python3
"""Writes shaders/*.gdshaderinc, the shader code the plugin ships for the users' own
shaders, from the built plugin (BulletStatus2D.debug_get_shader_include, written in
src/combat/status_shader2d.cpp), and copies the folder into the addon of the Godot
project. Run it after changing that code: combat/test_own_materials fails until then.

    GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py && python3 tools/update_shaders.py

Every successful build copies the folder too (sync_shaders).
"""
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from paths import PROJECT_ROOT, SHADERS_SOURCE_DIR, get_plugin_dir  # noqa: E402

STATUS_INCLUDE = SHADERS_SOURCE_DIR / "status_surface.gdshaderinc"


def sync_shaders() -> None:
    """Copies shaders/ into the addon (nothing to do before the addon exists)."""
    if SHADERS_SOURCE_DIR.is_dir() and get_plugin_dir().is_dir():
        shutil.copytree(SHADERS_SOURCE_DIR, get_plugin_dir() / SHADERS_SOURCE_DIR.name, dirs_exist_ok=True)


def main() -> int:
    SHADERS_SOURCE_DIR.mkdir(exist_ok=True)
    before = STATUS_INCLUDE.read_text(encoding="utf-8") if STATUS_INCLUDE.is_file() else ""
    body = (
        f'var out := FileAccess.open("{STATUS_INCLUDE.as_posix()}", FileAccess.WRITE)\n'
        "out.store_string(BulletStatus2D.debug_get_shader_include())\n"
        "out.close()\n"
    )
    run = subprocess.run([sys.executable, str(PROJECT_ROOT / "tools" / "probe.py"), "-c", body], capture_output=True, text=True)
    after = STATUS_INCLUDE.read_text(encoding="utf-8") if STATUS_INCLUDE.is_file() else ""
    if run.returncode != 0 or "bb_status" not in after:
        print(run.stdout + run.stderr, file=sys.stderr)
        print("The plugin gave no shader code: build it first.", file=sys.stderr)
        return 1
    sync_shaders()
    print(f"{STATUS_INCLUDE.relative_to(PROJECT_ROOT)}: {'unchanged' if before == after else 'updated'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
