#!/bin/sh
# 21v: engine acceptance of facetedge generators, subelement generators
# (plain, indexed and chained) and the simplex iterator limits.  Each command
# runs alone on a fresh datafile, then "print 99" shows whether the command
# file continued.  Run from the repository root.
one() {
  out=$(printf '%s\nprint 99\nq\nq\n' "$2" | bin/evolver.exe -p1 "$1" 2>&1 | tr -d '\r')
  err=$(printf '%s\n' "$out" | grep -o 'ERROR [0-9]*: .*' | head -1)
  ok=$(printf '%s\n' "$out" | grep -c -E '(^|command:) *99$')
  if [ -n "$err" ]; then echo "$1: $2 => $err"; elif [ "$ok" = 1 ]; then echo "$1: $2 => ok"; else echo "$1: $2 => ?"; fi
}
# facetedge generators with each verb and with set/print
for v in list refine delete fix unfix dissolve vertex_average equiangulate edgeswap pop reverse_orientation; do
  one fe/cube.fe "$v facetedge where id == 1"
done
for a in "color red" "fixed" "no_refine" "density 2" "tag 3"; do one fe/cube.fe "set facetedge $a where id == 1"; done
one fe/cube.fe "print count(facetedge,1)"
one fe/cube.fe "print sum(facetedge,id)"
one fe/cube.fe "foreach facetedge fe where id < 3 do print fe.id"
one fe/cube.fe "foreach facetedge fe where id == 1 do print fe.edge[1].id"
one fe/cube.fe "foreach facetedge fe where id == 1 do print fe.facet[1].id"
# every parent -> child subelement pair
for p in vertex edge facet body facetedge; do
  for c in vertex edge facet body facetedge; do
    one fe/cube.fe "foreach $p pp where id == 1 do foreach pp.$c cc do print cc.id"
  done
done
for p in vertex edge facet body facetedge; do
  for c in vertex edge facet body facetedge; do
    one fe/cube.fe "foreach $p[1].$c cc do print cc.id"
  done
done
# indexed and chained forms
one fe/cube.fe "foreach edge[1].vertex[2].edge ee do print ee.id"
one fe/cube.fe "foreach edge[1].vertex[2] vv do print vv.id"
one fe/cube.fe "foreach edge[1].vertex do print id"
one fe/cube.fe "foreach edge[1] ee do print ee.id"
one fe/cube.fe "foreach edge[1] do print id"
one fe/cube.fe "foreach edge[1].vertex[3] vv do print vv.id"
one fe/cube.fe "foreach edge[1].vertex vertex do print id"
one fe/cube.fe "foreach edge.vertex vv do print vv.id"
one fe/cube.fe "foreach edge[1].vertex[2].edge[1].facet ff do print ff.id"
one fe/cube.fe "foreach facet ff where id == 1 do foreach ff.vertex[1].edge ee do print ee.id"
one fe/cube.fe "list edge[1].vertex"
one fe/cube.fe "refine facet[1].edge"
one fe/cube.fe "set edge[1].vertex color red"
one fe/cube.fe "set edge[1].vertex[1] x 0.5"
one fe/cube.fe "edge[1].vertex[1].x := 0.5"
one fe/cube.fe "print sum(edge[1].vertex, x)"
one fe/cube.fe "print sum(vertex[1].edge ee where ee.id > 1, length)"
one fe/cube.fe "print max(edge[1].vertex[2].facet, area)"
one fe/cube.fe "foreach facet ff where id == 1 do print sum(ff.edge, length)"
one fe/cube.fe "foreach facet ff where id == 1 do print sum(ff.vertex[1].edge, length)"
one fe/cube.fe "histogram(edge, length)"
one fe/cube.fe "loghistogram(facet where area > 0, area)"
one fe/cube.fe "histogram(vertex[1].edge, length)"
one fe/cube.fe "foreach facet ff where id == 1 do histogram(ff.edge, length)"
# single-element binding and default-name semantics
one fe/cube.fe "foreach vertex[3] vv do print x"
one fe/cube.fe "foreach vertex[3] vv do print vv.x"
one fe/cube.fe "foreach vertex[3] vv where x > 100 do print vv.x"
one fe/cube.fe "list vertex[3] vv"
one fe/cube.fe "list vertex[3] vv where vv.id == 3"
# simplex model iterator limits
for p in vertex edge facet body; do
  for c in vertex edge facet body; do
    one fe/simplex3.fe "foreach $p pp where id == 1 do foreach pp.$c cc do print cc.id"
  done
done
# membership tests in a where predicate, for every element type
for t in vertex edge facet body facetedge; do
  for k in "on_constraint 1" "hit_constraint 1" "on_boundary 1"; do
    one fe/mound.fe "print count($t where $k, 1)"
  done
  one fe/qmound.fe "print count($t where on_quantity vol, 1)"
done
one fe/mound.fe "print count(vertex where on_quantity qq, 1)"
one fe/mound.fe "print count(vertex where on_method_instance qq, 1)"
one fe/mound.fe "foreach edge ee where ee.on_constraint 1 do print ee.id"
one fe/mound.fe "print count(edge where on_constraint 0+1, 1) - count(edge where on_constraint 1, 1)"
