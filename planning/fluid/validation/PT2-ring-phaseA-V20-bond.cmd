force_deletion off;
star_finagling off;
mesh_budget := 0;
link_skipped := 0;
procedure topotrace(integer stage)
{
  topo_chi := sum(vertex where not fixed,valence > 0)-sum(edge,not fixed)+facet_count;
  printf "TOPO,%d,%.3f,%d,%d,%d,%d\n",stage,BO,mesh_passes,
    sum(vertex where not fixed,valence > 0),facet_count,topo_chi;
  if topo_chi != 0 then mesh_budget := 1;
}
procedure meshmaint()
{
  local hh, uu, vv, ww, common;
  topotrace(0);
  if mesh_budget then return;
  hh := sqrt(4*total_area/(sqrt(3)*4096));
  foreach edge ee where not fixed and length < 0.35*hh do
  { uu := ee.vertex[1].id; vv := ee.vertex[2].id; common := 0;
    foreach vertex[uu].edge ue do
    { ww := (ue.vertex[1].id == uu) ? ue.vertex[2].id : ue.vertex[1].id;
      if ww != vv then common += sum(vertex[vv].edge ve,sum(ve.vertex,id == ww));
    };
    if common == 2 and ee.valence == 2 then
    { delete edge[ee.id];
      topotrace(1);
      if mesh_budget then return;
    }
    else link_skipped += 1;
  };
  u 3; topotrace(2);
  if facet_count < 40000 then
  { refine edge where not fixed and length > 1.8*hh; }
  else mesh_budget := 1;
  topotrace(3);
  u 3; V; topotrace(4);
  mesh_passes += 1;
}
procedure rampbond(real bnew)
{
  local kk, bstart;
  bstart := BO;
  if bstart == bnew then return;
  for (kk := 1; kk <= 10; kk += 1)
  { BO := bstart+(bnew-bstart)*kk/10; recalc; g 10; meshmaint(); g 10; u; V;
    topotrace(10);
    if mesh_budget then return;
  };
}
setbond(0.3);
sectorcheck(); report();
printf "MAINT,%d,%d,%d\n",mesh_passes,mesh_budget,link_skipped;
dump ".sdd/tank/phaseA-v18/v20-bond.dmp";
q
q
