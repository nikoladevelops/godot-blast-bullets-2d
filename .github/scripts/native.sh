#!/usr/bin/env bash
# The release-only manifest already maps the editor to the release binary.
set -euo pipefail
bash .github/scripts/install_plugin.sh
python -c "import json, os; print('\n'.join(json.loads(os.environ['GODOT_VERSIONS'])))" | tr -d '\r' > versions.txt
while read -r version <&3; do
    GODOT_BIN=$(python .github/scripts/install_godot.py "$version" | tr -d '\r' | sed -n 's/^GODOT_BIN=//p')
    export GODOT_BIN
    echo "Test suites on Godot $version"
    if [[ "$KEY-$MODE" == linux-x86_64-debug && "$version" == "$(tail -n 1 versions.txt)" ]]; then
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
done 3< versions.txt
