fluid_solve;
printf "JAM solved E %.12f steps %d scale %g\n", total_energy, gui_converge_steps, scale;
e0 := total_energy; g 100; printf "JAM g100 only dE %.6g scale %g\n", total_energy-e0, scale;
e0 := total_energy; V; u; printf "JAM V,u dE %.6g\n", total_energy-e0;
e0 := total_energy; g 100; printf "JAM g100 after V,u dE %.6g scale %g E %.12f\n", total_energy-e0, scale, total_energy;
q
q
