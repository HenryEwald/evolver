#!/bin/sh
# Plan 2026-12-05 step 5 (R10): one fresh CLI run per maintenance operation
# on zv_collapse.dmp (template 15 right after fluid_prepare(0.8), written by
# zv-trace.cmd). Each run measures (mstat.inc) before the operation, after it,
# and after 100 further iterations without maintenance.
SEL="vertex where on_constraint 1 and not on_constraint zv_plane_1 and not on_constraint zv_plane_2"
mk(){ sed "s|OPNAME|$1|; s|OPS|$2|" op.tmpl > op_$1.cmd; }
mk none ""
mk u3 "u; u; u;"
mk V3 "V; V; V;"
mk uV3 "u; V; u; V; u; V;"
mk wallV "vertex_average $SEL; vertex_average $SEL;"
mk rawV "raw_vertex_average $SEL; raw_vertex_average $SEL;"
mk rawestV "rawest_vertex_average $SEL; rawest_vertex_average $SEL;"
mk urawestV "u; rawest_vertex_average $SEL; u; rawest_vertex_average $SEL; u;"
mk wallweed "wallweed(0.35); u; u;"
mk wallweedV "wallweed(0.35); u; vertex_average $SEL; u;"
mk w "w 1e-7;"
mk t "t 1e-4;"
mk meshmaint "fluid_meshmaint();"
for f in op_*.cmd; do evolver -p1 -f $f zv_collapse.dmp > $f.log 2>&1; done
grep -h '^MSTAT' op_*.log
