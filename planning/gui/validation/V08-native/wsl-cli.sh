#!/bin/sh
# V08-01 WSL CLI cross-check: run from the repository root inside WSL.
export EVOLVERPATH="$PWD/fe:$PWD/doc"
V=planning/gui/validation/V08-native
ls -l build-wsl/bin/evolver
build-wsl/bin/evolver -p1 -x $V/v08-generated.fe < $V/v08-cli.cmd > $V/cli-wsl-v08-generated.txt 2>&1
echo "generated exit $?"
build-wsl/bin/evolver -p1 -x planning/gui/fixtures/authoring/v08-quantities-handwritten.fe \
  < $V/v08-cli.cmd > $V/cli-wsl-v08-handwritten.txt 2>&1
echo "handwritten exit $?"
