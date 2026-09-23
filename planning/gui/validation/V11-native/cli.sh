#!/bin/sh
# V11 CLI reproduction: the generated procedures program, the handwritten command
# file and fe/cube.fe with the generated program as its read section, each run
# in the original CLI unthreaded, with -p1 and with -p2.  Output is normalized
# the same way as the GUI gate: prompt-echo lines ("Enter command:", "more>")
# and blank lines removed, the heap statistic's number masked.
# $1 is the evolver binary, $2 the output prefix (native or wsl).
V=planning/gui/validation/V11-native
E=$1; P=$2
norm() {
  tr -d '\r' | grep -v -e '^Enter command:' -e '^more>' -e '^[[:space:]]*$' |
    sed -E 's/^Total data memory: [0-9]+ bytes\.$/Total data memory: <heap> bytes./'
}
for T in "" -p1 -p2; do
  printf 'q\nq\n' | "$E" $T fe/cube.fe 2>&1 | norm > "$V/cli-$P-baseline$T.txt"
  printf 'read "%s"\nq\nq\n' "$V/v11-procedures-generated.cmd" | "$E" $T fe/cube.fe 2>&1 | norm > "$V/cli-$P-generated$T.txt"
  printf 'read "%s"\nq\nq\n' planning/gui/fixtures/authoring/v11-procedures-handwritten.cmd | "$E" $T fe/cube.fe 2>&1 | norm > "$V/cli-$P-handwritten$T.txt"
  printf 'q\nq\n' | "$E" $T "$V/v11-cube-procedures.fe" 2>&1 | norm > "$V/cli-$P-readsection$T.txt"
  # Program-only output: the lines after the baseline (banner and load).
  n=$(wc -l < "$V/cli-$P-baseline$T.txt")
  for K in generated handwritten readsection; do
    tail -n +$((n+1)) "$V/cli-$P-$K$T.txt" > "$V/cli-$P-$K$T.program.txt"
  done
  cmp -s "$V/cli-$P-generated$T.txt" "$V/cli-$P-handwritten$T.txt" && echo "$P$T generated = handwritten ($(wc -l < "$V/cli-$P-generated$T.program.txt") program lines)" || echo "$P$T generated != handwritten"
  cmp -s "$V/cli-$P-generated$T.txt" "$V/cli-$P-readsection$T.txt" && echo "$P$T generated = read section" || echo "$P$T generated != read section"
  grep -h '^V11 final' "$V/cli-$P-generated$T.program.txt" | sed "s/^/$P$T: /"
done
