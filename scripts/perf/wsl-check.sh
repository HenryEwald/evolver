#!/bin/bash
# Builds the CLI with PTHREADS in build-wsl and runs the smoke and threaded Hessian checks.
# gate.ps1 starts it from the repository root: wsl -e bash scripts/perf/wsl-check.sh
set -eo pipefail
export EVOLVER_THREAD_LIMIT=0   # the checks have small surfaces
build=build-wsl
if [ ! -f $build/CMakeCache.txt ]; then
  cmake -S . -B $build -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Release \
    -DEVOLVER_HEADLESS=ON -DEVOLVER_BUILD_GUI=OFF -DEVOLVER_OUTPUT_DIRECTORY="$PWD/$build/bin"
fi
cmake --build $build --parallel 8 2>&1 | grep -E "error|Error|Built target" || true
cmake --build $build | tail -1
grep -q -- -DPTHREADS $build/src/CMakeFiles/evolver.dir/flags.make
cmake -DEVOLVER_EXECUTABLE="$PWD/$build/bin/evolver" -P scripts/smoke.cmake
cmake -DEVOLVER_EXECUTABLE="$PWD/$build/bin/evolver" -P scripts/threaded-hessian.cmake
