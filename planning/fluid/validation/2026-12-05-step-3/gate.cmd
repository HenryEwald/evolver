check_increase off
t0 := clock;
fluid_solve;
printf "GATE E %.12f T %.2f steps %d F %d reason %g polish %g newton %g rejected %g active %g guard_now %g\n", total_energy, clock-t0, gui_converge_steps, facet_count, gui_converge_reason, gui_polish_state, gui_polish_newton, gui_polish_rejected, gui_polish_active, 0+check_increase;
printf "GATE polish start %.12f seek %.12f end %.12f\n", gui_polish_start, gui_polish_seek, gui_polish_energy;
foreach body bb do printf "BODY %d vol %.12f target %.12f pressure %.10f\n", bb.id, bb.volume, bb.target, bb.pressure;
printf "WET %.12f %.12f\n", wetted_area_Water_Bottom_plate_1.value, wetted_area_Water_Top_plate_1.value;
fluid_report();
q
q
