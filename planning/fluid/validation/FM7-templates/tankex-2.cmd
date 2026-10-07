conj_grad off; refine edge where on_constraint 1; refine edge where on_constraint 2; g 20; u; V; g 20; r; g 20; u; V; g 20; r; g 40; conj_grad on;
{ fm7_previous := 0; fm7_steps := 0; do { fm7_previous := total_energy; g; fm7_steps := fm7_steps + 1 } while (fm7_steps < 20000 and abs(fm7_previous - total_energy) > 1e-9 and breakflag == 0) };
printf "FM7_TANK %.17g\n",total_energy
printf "steps %g facets %d\n",fm7_steps,facet_count
q
q
