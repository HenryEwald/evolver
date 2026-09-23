// V08-01 quantity script: identical commands for the generated and the
// handwritten model.  Each stage prints the energy, area, element counts and
// every named quantity's value (%.17g); the fixed quantity also prints its
// target and Lagrange multiplier (pressure).
printf "V08 load energy %.17g\n", total_energy
printf "V08 load area %.17g\n", total_area
printf "V08 load vertices %g\n", vertex_count
printf "V08 load edges %g\n", edge_count
printf "V08 load facets %g\n", facet_count
printf "V08 load vol %.17g\n", vol.value
printf "V08 load vol_target %.17g\n", vol.target
printf "V08 load pot %.17g\n", pot.value
printf "V08 load flux %.17g\n", flux.value
printf "V08 load toplen %.17g\n", toplen.value
printf "V08 load zsum %.17g\n", zsum.value
g 5
printf "V08 g5 energy %.17g\n", total_energy
printf "V08 g5 area %.17g\n", total_area
printf "V08 g5 vertices %g\n", vertex_count
printf "V08 g5 edges %g\n", edge_count
printf "V08 g5 facets %g\n", facet_count
printf "V08 g5 vol %.17g\n", vol.value
printf "V08 g5 vol_pressure %.17g\n", vol.pressure
printf "V08 g5 pot %.17g\n", pot.value
printf "V08 g5 flux %.17g\n", flux.value
printf "V08 g5 toplen %.17g\n", toplen.value
printf "V08 g5 zsum %.17g\n", zsum.value
r
g 10
printf "V08 r1g10 energy %.17g\n", total_energy
printf "V08 r1g10 area %.17g\n", total_area
printf "V08 r1g10 vertices %g\n", vertex_count
printf "V08 r1g10 edges %g\n", edge_count
printf "V08 r1g10 facets %g\n", facet_count
printf "V08 r1g10 vol %.17g\n", vol.value
printf "V08 r1g10 vol_pressure %.17g\n", vol.pressure
printf "V08 r1g10 pot %.17g\n", pot.value
printf "V08 r1g10 flux %.17g\n", flux.value
printf "V08 r1g10 toplen %.17g\n", toplen.value
printf "V08 r1g10 zsum %.17g\n", zsum.value
r
g 10
printf "V08 r2g10 energy %.17g\n", total_energy
printf "V08 r2g10 area %.17g\n", total_area
printf "V08 r2g10 vertices %g\n", vertex_count
printf "V08 r2g10 edges %g\n", edge_count
printf "V08 r2g10 facets %g\n", facet_count
printf "V08 r2g10 vol %.17g\n", vol.value
printf "V08 r2g10 vol_pressure %.17g\n", vol.pressure
printf "V08 r2g10 pot %.17g\n", pot.value
printf "V08 r2g10 flux %.17g\n", flux.value
printf "V08 r2g10 toplen %.17g\n", toplen.value
printf "V08 r2g10 zsum %.17g\n", zsum.value
q
q
