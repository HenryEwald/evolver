t0 := clock;
fluid_solve;
printf "PROTO E %.12f T %.2f steps %d F %d\n", total_energy, clock-t0, gui_converge_steps, facet_count;
foreach body bb do printf "BODY %d vol %.12f target %.12f pressure %.10f\n", bb.id, bb.volume, bb.target, bb.pressure;
fluid_report();
q
q
