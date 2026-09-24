#!/bin/sh
# V13 Linux checks in WSL: a fresh build of the CLI and the engine from this
# checkout (src/bridge.c and src/iterate.c changed), the smoke check, the
# real-engine protocol harness, the protocol ctest, and the CLI replay of the
# saved V13 session.  The older build-wsl cache points at a previous checkout
# path, so V13 configures its own directories.
# Usage (repository root): wsl -d Ubuntu -- sh planning/gui/validation/V13-native/wsl.sh
set -e
R=$(pwd)
V=planning/gui/validation/V13-native
cmake -S . -B build-v13-wsl -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DEVOLVER_BUILD_ENGINE=ON \
  -DEVOLVER_OUTPUT_DIRECTORY="$R/build-v13-wsl/bin" > /dev/null
cmake --build build-v13-wsl --parallel 8 2>&1 | tail -2
export EVOLVERPATH="$R/fe:$R/doc"
cmake -DEVOLVER_EXECUTABLE="$R/build-v13-wsl/bin/evolver" -P scripts/smoke.cmake 2>&1 | tail -2
if python3 gui/protocol/test_real_engine.py build-v13-wsl/bin/evolver-engine > "$V/wsl-real-engine.txt" 2>&1
then echo "real engine harness: exit 0"; else echo "real engine harness: FAILED"; fi
echo "real engine PASS $(grep -c '^PASS' "$V/wsl-real-engine.txt") FAIL $(grep -c '^FAIL' "$V/wsl-real-engine.txt" || true)"
cmake -S gui/protocol -B build-v13-wsl-protocol -DCMAKE_POLICY_VERSION_MINIMUM=3.5 > /dev/null
cmake --build build-v13-wsl-protocol --parallel 8 2>&1 | tail -1
ctest --test-dir build-v13-wsl-protocol 2>&1 | grep -E 'tests passed|tests failed'
# The saved session, replayed by the Linux CLI from its own directory.
norm() {
  tr -d '\r' | sed -E -e 's/^[[:space:]]+//' -e ':a' -e 's/^(Enter command:|more>)[[:space:]]*//' -e 'ta' |
    grep -E '^(V13 |[0-9]+\. +(area|energy|length):|Vertices:)' || true
}
for T in "" -p1; do
  ( cd "$V/cli" && "$R/build-v13-wsl/bin/evolver" $T -f v13-session.cmd v13.fe < /dev/null 2>&1 ) | norm > "$V/cli-wsl$T-lines.txt"
  if cmp -s "$V/cli-wsl$T-lines.txt" "$V/gui-session-lines.txt"; then
    echo "WSL CLI$T: $(wc -l < "$V/cli-wsl$T-lines.txt") lines identical to the GUI session"
  else
    echo "WSL CLI$T: differs from the GUI session ($(wc -l < "$V/cli-wsl$T-lines.txt") lines)"
  fi
done
