// Plan 2026-12-05 step 5 (R4): seed and solve observables for template 10.
procedure geom ( integer tag ) {
  printf "G%d E %.12g V1 %.12g V2 %.12g T1 %.12g T2 %.12g facets %d floor_r %.10f ring_r %.10f ring_z %.10f\n", tag, total_energy,
    body[1].volume, body[2].volume, body[1].target, body[2].target, facet_count,
    avg(vertex vv where abs(vv.z) < 1e-9, sqrt(x^2+y^2)),
    avg(vertex vv where max(vv.edge,valence) == 3, sqrt(x^2+y^2)), avg(vertex vv where max(vv.edge,valence) == 3, z);
}
geom(0);
t0 := clock;
fluid_solve;
geom(1);
printf "STEPS %d reason %d P1 %.10g P2 %.10g scale %.3e time %.1f\n", gui_converge_steps, gui_converge_reason, body[1].pressure, body[2].pressure, scale, clock-t0;
q
q
