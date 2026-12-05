procedure small2 ( integer it ) {
  local amax, nw, np, nl, cx, cy, cz;
  amax := max(facet,area);
  foreach facet ff where area < 1e-4*amax do {
    nw := sum(ff.vertex, hit_constraint 1);
    np := sum(ff.vertex, on_constraint zv_plane_1 or on_constraint zv_plane_2);
    nl := sum(ff.vertex, hit_constraint zv_lock_1 or hit_constraint zv_lock_2 or hit_constraint zv_lock_3 or hit_constraint zv_lock_4);
    cx := avg(ff.vertex, x); cy := avg(ff.vertex, y); cz := avg(ff.vertex, z);
    printf "SMALL2 it %d f %d area %.3e wallhit %d vane %d lockhit %d c %.4f %.4f %.4f rho %.4f lmin %.3e lmax %.3e\n", it, ff.id, ff.area, nw, np, nl, cx, cy, cz, sqrt(cx^2+cy^2), min(ff.edge,length), max(ff.edge,length);
  };
}
small2(0);
for ( itn := 10 ; itn <= 150 ; itn += 10 ) { g 10; if itn imod 20 == 0 then { u; }; };
small2(150);
q
q
