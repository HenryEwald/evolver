check_increase off
t0 := clock;
fluid_solve;
printf "GATE E %.15g T %.2f steps %d F %d V %d\n", total_energy, clock-t0, gui_converge_steps, facet_count, vertex_count;
printf "GATE reason %g polish %g newton %g rejected %g active %g guard_now %g\n", gui_converge_reason, gui_polish_state, gui_polish_newton, gui_polish_rejected, gui_polish_active, 0+check_increase;
printf "GATE polish start %.15g seek %.15g end %.15g\n", gui_polish_start, gui_polish_seek, gui_polish_energy;
foreach body bb do printf "BODY %d vol %.15g target %.15g pressure %.12g\n", bb.id, bb.volume, bb.target, bb.pressure;
q
q
