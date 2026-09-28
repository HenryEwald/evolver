#!/bin/sh
# 21w: engine acceptance of every set/unset attribute, element attribute
# assignment, quantity/method assignment and element operation, per element
# type.  Each command runs alone on a fresh copy of probe.fe (fe/cube.fe with
# a constraint, a boundary, extra attributes, a named quantity, a method
# instance and an optimizing parameter), then "print 99" shows whether the
# command file continued.  Run from the repository root.
P=planning/gui/validation/21w-elementops/probe.fe
one() {
  out=$(printf '%s\nprint 99\nq\nq\n' "$2" | bin/evolver.exe -p1 "$1" 2>&1 | tr -d '\r')
  err=$(printf '%s\n' "$out" | grep -o -E '(SYNTAX |)ERROR [0-9]*: .*' | head -1)
  ok=$(printf '%s\n' "$out" | grep -c -E '(^|command:) *99$')
  b=$(basename "$1"); if [ -n "$err" ]; then echo "$b: $2 => $err"; elif [ "$ok" = 1 ]; then echo "$b: $2 => ok"; else echo "$b: $2 => ? (no prompt: the CLI ended)"; fi
}
T="vertex edge facet body facetedge"
echo "# set, attributes without a value"
for a in fixed no_refine bare noncontent nodisplay axial_point tetra_point triple_point hit_partner; do
  for t in $T; do one $P "set $t $a where id == 1"; done
done
echo "# set, attributes with a value"
for a in "frontbody 1" "backbody 1" "color red" "frontcolor red" "backcolor red" "density 2" "tension 2" \
         "original 1" "volconst 0.1" "volume 2" "target 2" "pressure 1" "opacity 0.5" "constraint 1" \
         "boundary 1" "tag 3" "x 0.1" "y 0.1" "z 0.1" "x[2] 0.1" "phase 1" "wrap 0" "orientation 1" "p1 0.5"; do
  for t in $T; do one $P "set $t $a where id == 1"; done
done
echo "# unset"
for a in fixed hit_partner bare no_refine noncontent nodisplay density volume target pressure triple_point \
         tetra_point axial_point frontbody backbody bodies "constraint 1" "boundary 1"; do
  for t in $T; do one $P "unset $t $a where id == 1"; done
done
echo "# extra attributes"
one $P "set vertex vx 2 where id == 1"
one $P "set vertex vn[2] 2 where id == 1"
one $P "set vertex vn 2 where id == 1"
one $P "set vertex.vx 2 where id == 1"
one $P "set vertex vv vx vv.id where id == 1"
one $P "set edge ex 3"
one $P "set facet fx[1][2] 3"
one $P "set body bx volume"
one $P "set edge vx 2"
one $P "set vertex nosuch 2"
one $P "unset vertex vx"
one $P "foreach vertex vv where id == 1 do set vv vx 3"
one $P "foreach vertex vv where id == 1 do set vv.vn[1] 3"
one $P "foreach vertex vv where id == 1 do { set vv color red }"
one $P "foreach facet ff where id == 1 do set ff color red"
one $P "foreach facet ff where id == 1 do fix ff"
one $P "foreach edge ee where id == 1 do refine ee"
one $P "foreach facet ff where id == 1 do list ff"
echo "# element attribute assignment"
for a in "x" "y" "z" "x[2]" "w" "vx" "vn[2]" "color" "frontcolor" "backcolor" "density" "tension" "opacity" \
         "tag" "target" "pressure" "volconst" "volume" "id" "oid" "length" "area" "valence" "fixed" "no_refine" \
         "wrap" "original" "frontbody" "backbody" "phase" "orientation" "constraint" "p1" "ex" "fx[1][2]" "bx"; do
  for t in vertex edge facet body; do one $P "$t[1].$a := 1"; done
done
one $P "foreach vertex vv where id == 1 do vv.vn[3] += 2"
one $P "foreach facet ff where id == 1 do ff.vertex[1].vx := 2"
one $P "foreach facet ff where id == 1 do ff.edge[2].ex := 2"
echo "# quantity and method instance"
for t in $T; do
  one $P "set $t quantity qq where id == 1"
  one $P "unset $t quantity qq where id == 1"
  one $P "set $t method_instance mm where id == 1"
  one $P "unset $t method_instance mm where id == 1"
done
one $P "set edge qq where id == 1"
one $P "set facet mm where id == 1"
one $P "set edge quantity nosuch"
one $P "set facet method_instance nosuch"
echo "# element operations"
for v in show show_expr t1_edgeswap pop_tri_to_edge pop_edge_to_tri pop_quad_to_quad raw_vertex_average \
         rawest_vertex_average; do
  for t in $T; do one $P "$v $t where id == 1"; done
done
one fe/cube.fe "show_expr edges where 1"
one fe/cube.fe "show facets where id < 3"
one fe/cube.fe "show edge"
for t in $T; do one fe/popstr.fe "t1_edgeswap $t where id == 1"; done
echo "# fix and unfix by name, list forms"
for c in "fix qq" "unfix qq" "fix pp" "unfix pp" "fix mm" "fix nosuch" "list topinfo" "list bottominfo" \
         "list attributes" "list procedures" "list qq" "list quantity qq" "list mm" "list method_instance mm" \
         "list constraint 1" "list boundary 1"; do one $P "$c"; done
echo "# creation functions"
one $P "nv := new_vertex(0.5,0.5,2); print vertex[nv].z"
one $P "e1 := new_edge(1,3); print edge[e1].length"
one $P "e1 := new_edge(1,3); f1 := new_facet(1,2,-e1); print facet[f1].area"
one $P "b1 := new_body; print b1"
one $P "print new_vertex(1)"
one $P "print new_vertex()"
one $P "print new_edge(1)"
one $P "print new_facet()"
one $P "print new_body()"
echo "# without everything_quantities (fe/cube.fe): noncontent"
for t in $T; do one fe/cube.fe "set $t noncontent where id == 1"; one fe/cube.fe "unset $t noncontent where id == 1"; done
echo "# an indexed extra attribute over a generator, with and without where"
one $P "set vertex vn[2] 2"
one $P "set vertex vn[2] 2 where id == 1"
one $P "set vertex vv vn[2] 2 where vv.id == 1"
one $P "foreach vertex vv where id == 1 do set vv vn[2] 2"
one $P "set vertex vn 2 where id == 1"
one $P "set facet fx[1][2] 3 where id == 1"
echo "# show enters the graphics prompt: the next line is read as a graphics command"
one fe/cube.fe "show edges"
echo "# facetedge assignment and the remaining assignment and unset cases"
for a in density tension original phase orientation constraint color vx; do one $P "facetedge[1].$a := 1"; done
for t in vertex edge facet; do one $P "$t[1].boundary := 1"; one fe/cube.fe "$t[1].noncontent := 1"; done
for a in color frontcolor opacity tag x wrap phase orientation original volconst p1; do one $P "unset facet $a"; done
one $P "set vertex vv vx where vv.id == 1"
