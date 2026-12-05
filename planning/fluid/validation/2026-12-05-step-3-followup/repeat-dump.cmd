check_increase off
fluid_solve;
printf "X1 E %.15g reason %g polish %g newton %g guard %g\n", total_energy, gui_converge_reason, gui_polish_state, gui_polish_newton, 0+check_increase;
e_lag := total_energy;
quadratic;
printf "X2 quadratic E %.15g rel %.3g\n", total_energy, (total_energy-e_lag)/e_lag;
lagrange 2;
printf "X3 back E %.15g diff %.3g\n", total_energy, total_energy-e_lag;
fluid_solve;
printf "X4 again E %.15g reason %g polish %g newton %g guard %g F %d\n", total_energy, gui_converge_reason, gui_polish_state, gui_polish_newton, 0+check_increase, facet_count;
foreach body bb do printf "BODY %d vol %.15g target %.15g pressure %.12g\n", bb.id, bb.volume, bb.target, bb.pressure;
dump "<dump path>";
q
q
