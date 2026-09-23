// V08-03 shared script for the periodic tube and fe/twointor.fe: identical
// commands for the generated (or re-emitted) and the handwritten model.  Each
// stage prints the energy, element counts, body 1 volume and, at load, the
// nine torus period entries (%.17g); `extra` is the representative's own value.
printf "V08P load energy %.17g\n", total_energy
printf "V08P load vertices %g\n", vertex_count
printf "V08P load edges %g\n", edge_count
printf "V08P load facets %g\n", facet_count
printf "V08P load volume %.17g\n", body[1].volume
printf "V08P load period11 %.17g\n", torus_periods[1][1]
printf "V08P load period12 %.17g\n", torus_periods[1][2]
printf "V08P load period13 %.17g\n", torus_periods[1][3]
printf "V08P load period21 %.17g\n", torus_periods[2][1]
printf "V08P load period22 %.17g\n", torus_periods[2][2]
printf "V08P load period23 %.17g\n", torus_periods[2][3]
printf "V08P load period31 %.17g\n", torus_periods[3][1]
printf "V08P load period32 %.17g\n", torus_periods[3][2]
printf "V08P load period33 %.17g\n", torus_periods[3][3]
g 5
printf "V08P g5 energy %.17g\n", total_energy
printf "V08P g5 volume %.17g\n", body[1].volume
r
g 10
printf "V08P r1g10 energy %.17g\n", total_energy
printf "V08P r1g10 vertices %g\n", vertex_count
printf "V08P r1g10 edges %g\n", edge_count
printf "V08P r1g10 facets %g\n", facet_count
printf "V08P r1g10 volume %.17g\n", body[1].volume
