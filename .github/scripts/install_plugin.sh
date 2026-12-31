#!/usr/bin/env bash
# Install this job's binaries, including platform-specific bundles and shaders.
set -euo pipefail
python - <<'PY'
import os
import shutil
import tempfile
from pathlib import Path
from tools.load_check import addon_from_build

with tempfile.TemporaryDirectory(dir=os.environ["RUNNER_TEMP"]) as folder:
    addon = addon_from_build(Path("bin"), Path(folder))
    shutil.copytree(addon, Path("test_project/addons") / addon.name, dirs_exist_ok=True)
PY
