#!/bin/sh
# V08-02 WSL CLI cross-check: run from the repository root inside WSL.
export EVOLVERPATH="$PWD/fe:$PWD/doc"
V=planning/gui/validation/V08-02-native
F=planning/gui/fixtures/authoring
ls -l build-wsl/bin/evolver
for m in cube string; do
  if [ $m = cube ]; then g=$V/v08-quadratic-generated.fe; h=$F/v08-quadratic-cube-handwritten.fe
  else g=$V/v08-string-generated.fe; h=$F/v08-string-handwritten.fe; fi
  build-wsl/bin/evolver -p1 -x $g < $V/v08-02-$m.cmd > $V/cli-wsl-$m-generated.txt 2>&1
  echo "$m generated exit $?"
  build-wsl/bin/evolver -p1 -x $h < $V/v08-02-$m.cmd > $V/cli-wsl-$m-handwritten.txt 2>&1
  echo "$m handwritten exit $?"
done
