#!/usr/bin/env bash
# The release-only manifest already maps the editor to the release binary.
set -euo pipefail
bash .github/scripts/install_plugin.sh
if [[ "$KEY" == linux-x86_64 ]]; then
    for lib in bin/linux/*.so; do
        readelf -W --dyn-syms "$lib" > symbols.txt
        if grep -E " UNIQUE |<OS specific>: 10" symbols.txt; then
            echo "::error::$lib has GNU unique symbols"
            exit 1
        fi
    done
fi
if [[ "$KEY-$MODE" == linux-x86_64-debug ]]; then
    python tools/check_portability.py &
    portability=$!
    python tools/run_tests.py --self-test
    python tools/run_tests.py --report
    wait "$portability"
    python tools/run_editor_smoke.py
    bash tools/showcase/gdscript_warnings.sh
    bash tools/showcase/check.sh
else
    python tools/run_tests.py --report
fi
