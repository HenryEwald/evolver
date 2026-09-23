// V08-02 shared script for the quadratic cube and the string loop: identical
// commands for the generated and the handwritten model.  Each stage prints
// the energy, element counts and model settings (%.17g); `extra` is the
// representative's own value: the body volume of the cube, the enclosed area
// quantity of the string.
printf "V08M load energy %.17g\n", total_energy
printf "V08M load vertices %g\n", vertex_count
printf "V08M load edges %g\n", edge_count
printf "V08M load facets %g\n", facet_count
printf "V08M load order %g\n", lagrange_order
printf "V08M load integral_1d %g\n", integral_order_1d
printf "V08M load integral_2d %g\n", integral_order_2d
g 5
printf "V08M g5 energy %.17g\n", total_energy
r
g 10
printf "V08M r1g10 energy %.17g\n", total_energy
printf "V08M r1g10 vertices %g\n", vertex_count
printf "V08M r1g10 edges %g\n", edge_count
printf "V08M r1g10 facets %g\n", facet_count
