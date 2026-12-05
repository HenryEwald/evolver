check_increase off
fluid_solve;
printf "LIN E %.12f reason %g polish %g newton %g rejected %g\n", total_energy, gui_converge_reason, gui_polish_state, gui_polish_newton, gui_polish_rejected;
M 2;
recalc;
printf "QUAD start E %.12f F %d\n", total_energy, facet_count;
fluid_hessian_polish();
printf "REJ polish %g newton %g rejected %g active %g guard_now %g\n", gui_polish_state, gui_polish_newton, gui_polish_rejected, gui_polish_active, 0+check_increase;
printf "REJ start %.12f seek %.12f end %.12f now %.12f\n", gui_polish_start, gui_polish_seek, gui_polish_energy, total_energy;
ee := total_energy;
recalc;
printf "REJ recalc %.12f diff %.3g\n", total_energy, total_energy-ee;
foreach body bb do printf "BODY %d vol %.12f target %.12f pressure %.10f\n", bb.id, bb.volume, bb.target, bb.pressure;
check_increase on
fluid_hessian_polish();
printf "REJ2 polish %g newton %g rejected %g active %g guard_now %g\n", gui_polish_state, gui_polish_newton, gui_polish_rejected, gui_polish_active, 0+check_increase;
q
q
