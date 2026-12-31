#!/usr/bin/env bash
# Accept a plain stable version as well as a release tag.
set -euo pipefail
version="${GODOT_VERSION:-4.8-stable}"
if [[ "$version" != *-* ]]; then version+="-stable"; fi
exec python3 "$(dirname "$0")/install_godot.py" "$version"
