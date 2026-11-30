#!/usr/bin/env bash
# Linux stand-in for regressions.ps1 in a cloud container (diagnostic only;
# Windows-native gates stay blocked). One route per GUI process, on a real X
# server (Xvfb, xcb platform), never the offscreen or minimal platform.
#
#   planning/gui/validation/run-routes.sh <build-gui> <engine> <out> route...
#
# Each route runs with the same arguments regressions.ps1 uses and writes its
# evidence to <out>/<route>/. Set ROUTE_ENV="QT_SCALE_FACTOR=2" to add
# environment for every route. Prints "route PASS|FAIL pass/total secs exit".
set -u
build=$1 engine=$(realpath "$2") out=$3; shift 3
gui=$build/gui/bin/evolver-gui
mkdir -p "$out"
if [ -z "${DISPLAY:-}" ]; then
  n=91; while [ -e /tmp/.X$n-lock ]; do n=$((n+1)); done   # a free display
  Xvfb :$n -screen 0 1600x960x24 -nolisten tcp >/dev/null 2>&1 &
  xvfb=$!; export DISPLAY=:$n; sleep 1
  trap 'kill $xvfb 2>/dev/null' EXIT
fi
export QT_QPA_PLATFORM=xcb
for route in "$@"; do
  dir=$out/$route
  rm -rf "$dir"; mkdir -p "$dir"
  case $route in
    workflow|design-start|control-ledger) args=(--engine "$engine" --directory . "--verify-$route" "$dir") ;;
    shell) args=(--verify "$dir") ;;
    *) args=(--engine "$engine" --model fe/cube.fe --directory . "--verify-$route" "$dir") ;;
  esac
  start=$(date +%s)
  env ${ROUTE_ENV:-} timeout 900 "$gui" -qwindowgeometry 1600x960+0+0 "${args[@]}" \
    >"$dir/stdout.txt" 2>"$dir/stderr.txt"
  code=$?
  secs=$(( $(date +%s) - start ))
  pass=$(grep -c '^PASS ' "$dir/checks.txt" 2>/dev/null || true)
  fail=$(grep -c '^FAIL ' "$dir/checks.txt" 2>/dev/null || true)
  status=PASS
  if [ ! -s "$dir/checks.txt" ] || [ "${fail:-0}" -gt 0 ] || [ $code -ne 0 ]; then status=FAIL; fi
  echo "$route $status ${pass:-0}/$(( ${pass:-0} + ${fail:-0} )) ${secs}s exit=$code"
  grep '^FAIL ' "$dir/checks.txt" 2>/dev/null | sed 's/^/    /'
done
