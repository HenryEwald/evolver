target_tolerance := 1e-7;
volgrads_every on;
procedure meshmaint();
mesh_passes := 0;
mesh_budget := 0;
procedure meshmaint()
{
  local hh;
  hh := sqrt(4*total_area/(sqrt(3)*4096));
  delete edge where not fixed and length < 0.35*hh;
  u 3;
  if facet_count < 40000 then
  { refine edge where not fixed and length > 1.8*hh; }
  else mesh_budget := 1;
  u 3; V;
  mesh_passes += 1;
}
procedure relax(integer maxit)
{
  local it, olde, idleblocks, changed;
  it := 0; idleblocks := 0; relax_converged := 0;
  do
  { changed := 0;
    if it imod 20 == 0 then
    { if min(edge where not fixed,length) <= 0 or min(facet,area) <= 1e-12 then
      { meshmaint(); changed := 1; }
      else if max(edge where not fixed,length)/min(edge where not fixed,length) > 8 or
              max(facet,area)/min(facet,area) > 80 then
      { meshmaint(); changed := 1; };
    };
    if changed then idleblocks := 0;
    olde := total_energy; g 10; it += 10; idleblocks += 1;
    if it imod 20 == 0 then { u; };
    relax_change := abs(total_energy-olde)/(1+abs(total_energy));
    if idleblocks >= 2 and relax_change < 1e-7 and
       min(edge where not fixed,length) > 0 and min(facet,area) > 1e-12 then
    { if max(edge where not fixed,length)/min(edge where not fixed,length) <= 10 and
         max(facet,area)/min(facet,area) <= 100 then
      { relax_converged := 1; break; };
    };
  } while it < maxit and not mesh_budget;
  relax_iters := it;
}
gomesh;
sectorcheck(); report();
printf "MAINT,%d,%d\n",mesh_passes,mesh_budget;
dump ".sdd/tank/phaseA-v18/prepare.dmp";
q
q
