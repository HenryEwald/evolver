// Plan 2026-12-05 step 5 (R10): traced relax on template 15.
mlabel := 0; tit := 0;
procedure mstat ( ) {
  local chi, amin, amax, lmin, lmax, ar, lr;
  chi := sum(vertex where not fixed,valence > 0)-sum(edge,not fixed)+facet_count;
  amin := min(facet,area); amax := max(facet,area);
  lmin := min(edge where not fixed,length); lmax := max(edge where not fixed,length);
  ar := -1; lr := -1;
  if amin > 0 then { ar := amax/amin };
  if lmin > 0 then { lr := lmax/lmin };
  printf "MSTAT %d it %d chi %d V %.12g E %.12g amin %.3e amax %.3e lmin %.3e lmax %.3e aratio %.3e lratio %.3e wall %d vane1 %d vane2 %d facets %d scale %.3e\n",
    mlabel, tit, chi, body[1].volume, total_energy, amin, amax, lmin, lmax, ar, lr,
    sum(vertex, on_constraint 1), sum(vertex, on_constraint zv_plane_1), sum(vertex, on_constraint zv_plane_2), facet_count, scale;
}
procedure smallf ( ) {
  local amax;
  amax := max(facet,area);
  foreach facet ff where area < 1e-4*amax do {
    printf "SMALL %d facet %d area %.3e edges", mlabel, ff.id, ff.area;
    foreach ff.edge ee do printf " %.3e(v%d f%d)", ee.length, ee.valence, ee.fixed;
    printf " verts";
    foreach ff.vertex vv do printf " %d[w%d p1%d p2%d fx%d val%d]", vv.id, vv.on_constraint 1, vv.on_constraint zv_plane_1, vv.on_constraint zv_plane_2, vv.fixed, vv.valence;
    printf "\n";
  };
}
dumped := 0;
procedure trelax ( integer maxit ) {
  local it, olde, lastmaint;
  it := 0;
  lastmaint := -1000;
  fluid_relax_converged := 0;
  do {
    tit := it;
    if it-lastmaint >= 100 and (min(facet,area) <= 1e-12 or
       max(edge where not fixed,length) > 10*min(edge where not fixed,length) or
       max(facet,area) > 100*min(facet,area)) then {
      mlabel := 1; mstat(); smallf();
      if dumped == 0 and min(facet,area) < 1e-8 then { dump "zv_collapse.dmp"; dumped := 1; printf "DUMPED it %d\n", it };
      fluid_meshmaint();
      mlabel := 2; mstat();
      lastmaint := it;
      if fluid_topo_failed then {
        break;
      };
    };
    olde := total_energy;
    g 10;
    it += 10;
    if breakflag != 0 then {
      break;
    };
    if it imod 20 == 0 then {
      u;
    };
    if it imod 100 == 0 then { mlabel := 3; tit := it; mstat() };
    fluid_relax_change := abs(total_energy-olde)/(1+abs(total_energy));
    if fluid_relax_change < 1e-7 and it-lastmaint >= 30 and min(facet,area) > 1e-12 and
       max(edge where not fixed,length) <= 10*min(edge where not fixed,length) and
       max(facet,area) <= 100*min(facet,area) then {
      fluid_relax_converged := 1;
      break;
    };
  } while it < maxit;
  fluid_relax_iterations := it;
}
fluid_prepare(0.8);
mlabel := 0; mstat();
dump "zv_prepared.dmp";
trelax(2000);
mlabel := 9; mstat(); smallf();
printf "RELAX converged %d iterations %d change %g\n", fluid_relax_converged, fluid_relax_iterations, fluid_relax_change;
dump "zv_relaxed.dmp";
q
q
