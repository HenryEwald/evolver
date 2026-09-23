// V08-02 CLI script for the string loop: v08-models.cmd, the enclosed area quantity, then quit.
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
printf "V08M r1g10 extra %.17g\n", enclosed.value
q
q
