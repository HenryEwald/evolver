fluid_solve
printf "ENERGY_SOLVE %.17g\n", total_energy
printf "COUNTS %d %d %d %d\n", vertex_count, edge_count, facet_count, body_count
g 500
printf "ENERGY_G500 %.17g\n", total_energy
g 500
printf "ENERGY_G1000 %.17g\n", total_energy
printf "VOLUME %.17g\n", body[1].volume
q
q
