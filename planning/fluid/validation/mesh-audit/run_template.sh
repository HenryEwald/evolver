#!/bin/bash
# usage: run_template.sh file.fe outdir
f=$1; out=$2; n=$(basename $f .fe)
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
export EVOLVERPATH=$ROOT/fe:$ROOT/doc
cat > $out/$n.cmd <<'C'
print_stats := { printf "STATS V %d E %d F %d energy %.15g\n", vertex_count, edge_count, facet_count, total_energy; foreach body bb do printf "BODY %d vol %.15g target %.15g pressure %.15g\n", bb.id, bb.volume, bb.target, bb.pressure; }
print_stats;
gs0 := clock;
fluid_solve;
printf "SOLVE_SECONDS %.3f\n", clock-gs0;
printf "CONVERGE_STEPS %d\n", gui_converge_steps;
print_stats;
fluid_report();
q
q
C
start=$(date +%s.%N)
timeout 1800 $ROOT/bin/evolver -x -f $out/$n.cmd $f < /dev/null > $out/$n.log 2>&1
rc=$?
end=$(date +%s.%N)
echo "$n rc=$rc wall=$(echo "$end - $start" | bc)" >> $out/summary.txt
