rmax := 1
zmax := 0.55
recalc
gui_converge_previous := total_energy
gui_converge_steps := 0
printf "FINAL_ENERGY %.17g\n", total_energy
printf "FINAL_COUNTS %d %d %d %d\n", vertex_count, edge_count, facet_count, body_count
printf "FINAL_RING_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
printf "FINAL_ENERGY_DELTA %.17g STEPS %d\n", abs(gui_converge_previous-total_energy), gui_converge_steps
check
q
q
