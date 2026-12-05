oplabel := "start";
mlabel := 0; tit := 0;
procedure mstat ( ) {
  local chi, amin, amax, lmin, lmax, ar, lr;
  chi := sum(vertex where not fixed,valence > 0)-sum(edge,not fixed)+facet_count;
  amin := min(facet,area); amax := max(facet,area);
  lmin := min(edge where not fixed,length); lmax := max(edge where not fixed,length);
  ar := -1; lr := -1;
  if amin > 0 then { ar := amax/amin };
  if lmin > 0 then { lr := lmax/lmin };
  printf "MSTAT %s it %d chi %d V %.12g E %.12g amin %.3e aratio %.3e lratio %.3e wall %d vane1 %d vane2 %d facets %d small_wall %d small_vane %d\n",
    oplabel, tit, chi, body[1].volume, total_energy, amin, ar, lr,
    sum(vertex, on_constraint 1), sum(vertex, on_constraint zv_plane_1), sum(vertex, on_constraint zv_plane_2), facet_count,
    sum(facet ff where ff.area < 1e-4*amax, sum(ff.vertex,on_constraint zv_plane_1 or on_constraint zv_plane_2)==0),
    sum(facet ff where ff.area < 1e-4*amax, sum(ff.vertex,on_constraint zv_plane_1 or on_constraint zv_plane_2)>0);
}
// Topology-guarded deletion of short wall-only edges (both ends on the tank
// wall and on neither vane plane), with the meshmaint neighbour test.
procedure wallweed ( real frac ) {
  local hh, uu, vv, ww, common;
  hh := sqrt(4*total_area/(sqrt(3)*fluid_mesh_target));
  foreach edge ee where not fixed and valence == 2 and length < frac*hh and
      ee.vertex[1].on_constraint 1 and ee.vertex[2].on_constraint 1 and
      not ee.vertex[1].on_constraint zv_plane_1 and not ee.vertex[1].on_constraint zv_plane_2 and
      not ee.vertex[2].on_constraint zv_plane_1 and not ee.vertex[2].on_constraint zv_plane_2 do {
    uu := ee.vertex[1].id; vv := ee.vertex[2].id; common := 0;
    foreach vertex[uu].edge ue do {
      ww := (ue.vertex[1].id == uu) ? ue.vertex[2].id : ue.vertex[1].id;
      if ww != vv then { common += sum(vertex[vv].edge ve,sum(ve.vertex,id == ww)); };
    };
    if common == 2 then { delete edge[ee.id]; };
  };
}
procedure relax100 ( ) {
  local kk;
  for ( kk := 1 ; kk <= 10 ; kk += 1 ) {
    g 10;
    if kk imod 2 == 0 then {
      u;
    };
  };
}
