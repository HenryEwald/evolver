# Phase-01 baseline fixtures

Run each fixture only with a preserved before-change binary and the corresponding
model in `fe/`. Example after continuation 01a has built and copied the executable:

```sh
export EVOLVERPATH="$PWD/fe:$PWD/doc"
baseline=planning/gui/baseline/bin/fefab06-wsl-x86_64/evolver
"$baseline" -p1 -x -f planning/gui/fixtures/commands/cube.cmd fe/cube.fe
```

Capture stdout, stderr, exit status, binary hash, compiler/configuration, and model
and command hashes as specified in `../validation.md`. These files use only
non-graphics commands so unattended runs do not masquerade as graphics testing.
`100grain.cmd` intentionally measures load/count/consistency only to keep the
bootstrap baseline bounded. A failing or model-inapplicable command is evidence to
record and correct in continuation 01a, never a value to estimate.

Phase 02 adds `native_cube_dump.cmd` and `native_cube_reload.cmd`. The first runs
the accepted cube evolution/refinement sequence and writes
`planning/gui/validation/native-cube.dmp`; the second is supplied to an engine
started with that dump as its datafile and verifies energy, topology, body values,
consistency, and clean exit. These are real-engine headless checks, not graphics
validation.
