#!/bin/sh
# V08-04 CLI cross-check: generated vs handwritten bipyramid and original vs
# re-emitted fe/simplex3.fe, each unthreaded and with -p1 / -p2 (the
# src/tmain.c thread_stage_setup() simplex fix).  $1 is the evolver binary,
# $2 the output prefix (native or wsl).
V=planning/gui/validation/V08-04-native
E=$1; P=$2
S=planning/gui/fixtures/authoring/v08-simplex.cmd
run() { "$E" $3 -x "$1" < $S 2>&1 | grep -o "V08S.*" > "$V/cli-$P-$2.txt"; }
for T in "" -p1 -p2; do
  run $V/v08-simplex-generated.fe bipyramid-generated$T $T
  run planning/gui/fixtures/authoring/v08-simplex-handwritten.fe bipyramid-handwritten$T $T
  run fe/simplex3.fe simplex3-original$T $T
  run $V/simplex3-reemitted.fe simplex3-reemitted$T $T
done
for T in "" -p1 -p2; do
  cmp $V/cli-$P-bipyramid-generated$T.txt $V/cli-$P-bipyramid-handwritten.txt && echo "$P bipyramid generated$T = handwritten (unthreaded)"
  cmp $V/cli-$P-simplex3-reemitted$T.txt $V/cli-$P-simplex3-original.txt && echo "$P simplex3 re-emitted$T = original (unthreaded)"
done
wc -l $V/cli-$P-*.txt | tail -1
