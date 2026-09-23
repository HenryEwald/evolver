#!/bin/sh
# Engine acceptance of element verbs and set attributes per element type.
# Each command runs alone on a fresh fe/cube.fe with "where id == 1", then
# "print 99" shows whether the command file continued.
cd /c/Users/Henry/Documents/Research/evolver
one() {
  out=$(printf '%s\nprint 99\nq\nq\n' "$1" | bin/evolver.exe -p1 fe/cube.fe 2>&1 | tr -d '\r')
  err=$(printf '%s\n' "$out" | grep -o 'ERROR [0-9]*: .*' | head -1)
  ok=$(printf '%s\n' "$out" | grep -c '^ *99$')
  if [ -n "$err" ]; then echo "$1 => $err"; elif [ "$ok" = 1 ]; then echo "$1 => ok"; else echo "$1 => ?"; fi
}
for v in list refine delete fix unfix dissolve vertex_average equiangulate edgeswap pop reverse_orientation; do
  for t in vertex edge facet body; do one "$v $t where id == 1"; done
done
for a in "x 0.5" "color red" "frontcolor red" "backcolor red" "density 2" "opacity 0.5" "target 2" "pressure 1" "volconst 0.1" "fixed" "no_refine" "tag 3"; do
  for t in vertex edge facet body; do one "set $t $a where id == 1"; done
done
for a in "fixed" "no_refine" "color"; do
  for t in vertex edge facet body; do one "unset $t $a where id == 1"; done
done
