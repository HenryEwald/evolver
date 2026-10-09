printf "DECLARED_EPS %.17g\n", eps
fluid_solve
printf "NAMED_ENERGY %.17g\n", total_energy
printf "NAMED_DELTA %.17g STEPS %d\n", abs(gui_converge_previous-total_energy), gui_converge_steps
printf "NAMED_COUNTS %d %d %d %d\n", vertex_count, edge_count, facet_count, body_count
check
q
q
