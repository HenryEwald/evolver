#!/bin/sh
# V12 CLI reproduction of the text round trips.  Each handwritten fixture and
# the canonical text the GUI formatted from its blocks, and the block-edited
# V12 text (bytes kept) with its canonical form, run in the original CLI on
# fe/cube.fe unthreaded, with -p1 and with -p2.  Output is normalized the same
# way as the GUI gate: prompt-echo lines ("Enter command:", "more>") and blank
# lines removed, the heap statistic's number masked.
# $1 is the evolver binary, $2 the output prefix (native or wsl).
V=planning/gui/validation/V12-native
F=planning/gui/fixtures/authoring
E=$1; P=$2
norm() {
  tr -d '\r' | grep -v -e '^Enter command:' -e '^more>' -e '^[[:space:]]*$' |
    sed -E 's/^Total data memory: [0-9]+ bytes\.$/Total data memory: <heap> bytes./'
}
run() {  # name file option
  printf 'read "%s"\nq\nq\n' "$2" | "$E" $3 fe/cube.fe 2>&1 | norm > "$V/cli-$P-$1$3.txt"
}
for T in "" -p1 -p2; do
  for pair in "v09:$F/v09-program-handwritten.cmd:$V/v09-canonical.cmd" \
              "v10:$F/v10-control-handwritten.cmd:$V/v10-canonical.cmd" \
              "v11:$F/v11-procedures-handwritten.cmd:$V/v11-canonical.cmd" \
              "v12:$F/v12-roundtrip-handwritten.cmd:$V/v12-canonical.cmd" \
              "opaque:$F/v12-opaque-handwritten.cmd:$V/v12-opaque-canonical.cmd" \
              "edited:$V/v12-edited.cmd:$V/v12-edited-canonical.cmd"; do
    name=${pair%%:*}; rest=${pair#*:}; original=${rest%%:*}; canonical=${rest#*:}
    run "$name-original" "$original" "$T"
    run "$name-canonical" "$canonical" "$T"
    lines=$(wc -l < "$V/cli-$P-$name-original$T.txt")
    if cmp -s "$V/cli-$P-$name-original$T.txt" "$V/cli-$P-$name-canonical$T.txt"; then
      echo "$P$T $name original = canonical ($lines lines)"
    else
      echo "$P$T $name original != canonical"
    fi
  done
  grep -h '^V12 energy' "$V/cli-$P-v12-original$T.txt" | sed "s/^/$P$T: /"
done
