// ellipse-tube-shapes.cmd -- extra starting shapes for fe/ellipse-tube.fe:
// add_sleeve (connected sleeve), add_drop (end or side-seeded drop; two
// drops at phi0 = 0 and pi make a split sleeve).
// Load the datafile first, then (from the repository root):
//   read "fe/ellipse-tube-shapes.cmd"
// Rule for every shape: free-surface facets point out of the liquid and
// use their contact edges with a negative sign (as add_plug does).

define sl_w integer[257]
define sl_i0 integer[257]
define sl_i1 integer[257]
define sl_wt integer[257]
define sl_ew integer[257]
define sl_ewt integer[257]
define sl_ei0 integer[257]
define sl_ei1 integer[257]
define sl_r0 integer[257]
define sl_r1 integer[257]
define sl_d0 integer[257]
define sl_d1 integer[257]
define sl_v integer[257]
define sl_q integer[257]

// add_sleeve(z0, z1, s, nseg): annular film on the wall between z0 and z1.
// The open core is the ellipse scaled by core (0 < core < 1).
procedure add_sleeve(real z0, real z1, real core, integer nseg)
{
  local bb, kk, ang, ff;
  if nseg < 3 or nseg > 256 then
  { errprintf "add_sleeve: nseg must be between 3 and 256\n"; return; };
  if z1 <= z0 or core <= 0 or core >= 1 then
  { errprintf "add_sleeve: need z0 < z1 and 0 < core < 1\n"; return; };
  bb := new_body;
  for ( kk := 1 ; kk <= nseg ; kk += 1 )
  { ang := 2*pi*(kk-1)/nseg;
    sl_w[kk]  := new_vertex(a_e*cos(ang), b_e*sin(ang), z0);
    sl_wt[kk] := new_vertex(a_e*cos(ang), b_e*sin(ang), z1);
    set vertex[sl_w[kk]] constraint 1;
    set vertex[sl_wt[kk]] constraint 1;
    sl_i0[kk] := new_vertex(core*a_e*cos(ang), core*b_e*sin(ang), z0);
    sl_i1[kk] := new_vertex(core*a_e*cos(ang), core*b_e*sin(ang), z1);
    set vertex[sl_i0[kk]] constraint 2;
    set vertex[sl_i1[kk]] constraint 2;
  };
  sl_w[nseg+1] := sl_w[1];   sl_wt[nseg+1] := sl_wt[1];
  sl_i0[nseg+1] := sl_i0[1]; sl_i1[nseg+1] := sl_i1[1];
  for ( kk := 1 ; kk <= nseg ; kk += 1 )
  { sl_ew[kk]  := new_edge(sl_w[kk], sl_w[kk+1]);     // bottom contact, CCW
    sl_ewt[kk] := new_edge(sl_wt[kk+1], sl_wt[kk]);   // top contact, CW
    set edge[sl_ew[kk]] constraint 1;
    set edge[sl_ewt[kk]] constraint 1;
    sl_ei0[kk] := new_edge(sl_i0[kk], sl_i0[kk+1]);
    sl_ei1[kk] := new_edge(sl_i1[kk], sl_i1[kk+1]);
    sl_r0[kk] := new_edge(sl_i0[kk], sl_w[kk]);
    sl_r1[kk] := new_edge(sl_i1[kk], sl_wt[kk]);
    sl_d0[kk] := new_edge(sl_i0[kk], sl_w[kk+1]);
    sl_d1[kk] := new_edge(sl_i1[kk], sl_wt[kk+1]);
    sl_v[kk] := new_edge(sl_i0[kk], sl_i1[kk]);
    sl_q[kk] := new_edge(sl_i0[kk], sl_i1[kk+1]);
  };
  sl_r0[nseg+1] := sl_r0[1]; sl_r1[nseg+1] := sl_r1[1]; sl_v[nseg+1] := sl_v[1];
  for ( kk := 1 ; kk <= nseg ; kk += 1 )
  { // bottom annulus, normal -z
    ff := new_facet(sl_d0[kk], -sl_ew[kk], -sl_r0[kk]); set facet[ff] frontbody bb;
    ff := new_facet(sl_ei0[kk], sl_r0[kk+1], -sl_d0[kk]); set facet[ff] frontbody bb;
    // top annulus, normal +z
    ff := new_facet(sl_r1[kk], -sl_ewt[kk], -sl_d1[kk]); set facet[ff] frontbody bb;
    ff := new_facet(sl_d1[kk], -sl_r1[kk+1], -sl_ei1[kk]); set facet[ff] frontbody bb;
    // inner wall of the film, normal toward the axis
    ff := new_facet(sl_q[kk], -sl_v[kk+1], -sl_ei0[kk]); set facet[ff] frontbody bb;
    ff := new_facet(sl_v[kk], sl_ei1[kk], -sl_q[kk]); set facet[ff] frontbody bb;
  };
  recalc;
  set body[bb] target body[bb].volume;
  printf "add_sleeve: body %d, volume %g (expected %g)\n", bb, body[bb].volume,
     pi*a_e*b_e*(1-core^2)*(z1-z0);
}

define dr_ring integer[257]
define dr_edge integer[257]
define dr_spoke integer[257]

// add_drop(phi0, dphi, dz, depth, nseg): a drop on the wall centred at the
// ellipse parameter phi0 (0 = +x end of the major axis, pi = -x end).
// The contact loop is an ellipse in (phi, z) with half-widths dphi, dz;
// the apex sits depth inside the wall along the inward normal at phi0.
procedure add_drop(real phi0, real dphi, real dz, real depth, integer nseg)
{
  local bb, kk, tt, ph, cv, ff, nx, ny, nn;
  if nseg < 3 or nseg > 256 then
  { errprintf "add_drop: nseg must be between 3 and 256\n"; return; };
  bb := new_body;
  for ( kk := 1 ; kk <= nseg ; kk += 1 )
  { tt := 2*pi*(kk-1)/nseg;
    ph := phi0 + dphi*cos(tt);
    dr_ring[kk] := new_vertex(a_e*cos(ph), b_e*sin(ph), dz*sin(tt));
    set vertex[dr_ring[kk]] constraint 1;
  };
  dr_ring[nseg+1] := dr_ring[1];
  nx := cos(phi0)/a_e; ny := sin(phi0)/b_e; nn := sqrt(nx^2+ny^2);
  cv := new_vertex(a_e*cos(phi0) - depth*nx/nn, b_e*sin(phi0) - depth*ny/nn, 0);
  set vertex[cv] constraint 2;
  for ( kk := 1 ; kk <= nseg ; kk += 1 )
  { dr_edge[kk] := new_edge(dr_ring[kk], dr_ring[kk+1]);
    set edge[dr_edge[kk]] constraint 1;
    dr_spoke[kk] := new_edge(cv, dr_ring[kk]);
  };
  dr_spoke[nseg+1] := dr_spoke[1];
  for ( kk := 1 ; kk <= nseg ; kk += 1 )
  { ff := new_facet(dr_spoke[kk+1], -dr_edge[kk], -dr_spoke[kk]);
    set facet[ff] frontbody bb;
  };
  recalc;
  set body[bb] target body[bb].volume;
  printf "add_drop: body %d, volume %g\n", bb, body[bb].volume;
}
