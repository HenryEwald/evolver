procedure sectorcheck()
{
  local bad, has_space;
  audit_bad := 0; audit_missing := 0;
  foreach vertex vv where not fixed do
  { bad := tankf(vv.x,vv.y,vv.z) < -1e-8;
    if vv.on_constraint xpos and vv.x < -1e-8 then bad := 1;
    if vv.on_constraint xneg and vv.x > 1e-8 then bad := 1;
    if vv.on_constraint ypos and vv.y < -1e-8 then bad := 1;
    if vv.on_constraint yneg and vv.y > 1e-8 then bad := 1;
    if vv.on_constraint xzero and abs(vv.x) > 1e-8 then bad := 1;
    if vv.on_constraint yzero and abs(vv.y) > 1e-8 then bad := 1;
    if vv.on_constraint xpv and (vv.x-VW)*(RD-vv.x) < -1e-8 then bad := 1;
    if vv.on_constraint xnv and (-VW-vv.x)*(RD+vv.x) < -1e-8 then bad := 1;
    if vv.on_constraint ypv and (vv.y-VW)*(RD-vv.y) < -1e-8 then bad := 1;
    if vv.on_constraint ynv and (-VW-vv.y)*(RD+vv.y) < -1e-8 then bad := 1;
    if vv.on_constraint vz and ((HC+UVH)-vv.z)*(vv.z+HC) < -1e-8 then bad := 1;
    audit_bad += bad;
    has_space := vv.on_constraint xpos or vv.on_constraint xneg or
      vv.on_constraint ypos or vv.on_constraint yneg or
      vv.on_constraint xzero or vv.on_constraint yzero;
    if not has_space then audit_missing += 1;
  };
  audit_degenerate := sum(facet,area <= 1e-12);
  audit_edge_ratio := (min(edge where not fixed,length) > 0) ?
    max(edge where not fixed,length)/min(edge where not fixed,length) : 1e300;
  audit_area_ratio := (min(facet,area) > 0) ?
    max(facet,area)/min(facet,area) : 1e300;
  printf "AUDIT,%.3f,%.3f,%s,%d,%d,%d,%.12g,%.12g,%.12g,%d,%d,%.12g,%.12g\n",
    FILL,BO,start_label,audit_bad,audit_missing,audit_degenerate,
    audit_edge_ratio,audit_area_ratio,
    abs(body[1].volume-body[1].target)/body[1].target,
    relax_iters,relax_converged,relax_change,min(facet,area);
  printf "COUNTS,%d,%d,%d\n",sum(vertex,not fixed),sum(edge,not fixed),facet_count;
}

procedure report()
{
  local vg, vl;
  vg := body[1].volume; vl := VTANK-vg;
  on_tank := sum(vertex where not fixed,tankf(x,y,z) < CTOL);
  on_vane := sum(vertex where not fixed,hit_constraint xpos or hit_constraint xneg or
    hit_constraint ypos or hit_constraint yneg or hit_constraint xpv or
    hit_constraint xnv or hit_constraint ypv or hit_constraint ynv or hit_constraint vz);
  printf "%.3f,%.3f,%.2f,%.2f,%.2f,%.12g,%.12g,%.12g,%.12g,%.12g,%.12g,%.12g,%.12g,%.12g,%d,%d,%s\n",
    FILL,BO,AX,AY,AZ,vg,momx.value/vg,momy.value/vg,momz.value/vg,
    -momx.value/vl,-momy.value/vl,-momz.value/vl,total_area,total_energy,on_tank,on_vane,start_label;
}
start_label := "outflow";
kickrelax(0,0,-1); sectorcheck(); report();
dump ".sdd/tank/phaseA-v17/bo03-f0.80-outflow-retry.dmp";
q
q
