// V07 residual script: identical commands for the generated and the
// handwritten model. Each stage prints energy, area, counts and the
// largest level-set and boundary residual (%.17g).
printf "V07 load energy %.17g\n", total_energy
printf "V07 load area %.17g\n", total_area
printf "V07 load vertices %g\n", vertex_count
printf "V07 load edges %g\n", edge_count
printf "V07 load facets %g\n", facet_count
printf "V07 load on_c1 %g\n", count(vertices where on_constraint 1, 1)
printf "V07 load on_c2 %g\n", count(vertices where on_constraint 2, 1)
printf "V07 load on_b1 %g\n", count(vertices where on_boundary 1, 1)
printf "V07 load c1_residual %.17g\n", max(vertices where on_constraint 1, abs(z - ZMAX))
printf "V07 load c2_residual %.17g\n", max(vertices where on_constraint 2, abs(x^2 + y^2 - RMAX^2))
printf "V07 load b1_residual %.17g\n", max(vertices where on_boundary 1, abs(x - RMAX*cos(p1)) + abs(y - RMAX*sin(p1)) + abs(z + ZMAX))
g 5
printf "V07 g5 energy %.17g\n", total_energy
printf "V07 g5 area %.17g\n", total_area
printf "V07 g5 vertices %g\n", vertex_count
printf "V07 g5 edges %g\n", edge_count
printf "V07 g5 facets %g\n", facet_count
printf "V07 g5 on_c1 %g\n", count(vertices where on_constraint 1, 1)
printf "V07 g5 on_c2 %g\n", count(vertices where on_constraint 2, 1)
printf "V07 g5 on_b1 %g\n", count(vertices where on_boundary 1, 1)
printf "V07 g5 c1_residual %.17g\n", max(vertices where on_constraint 1, abs(z - ZMAX))
printf "V07 g5 c2_residual %.17g\n", max(vertices where on_constraint 2, abs(x^2 + y^2 - RMAX^2))
printf "V07 g5 b1_residual %.17g\n", max(vertices where on_boundary 1, abs(x - RMAX*cos(p1)) + abs(y - RMAX*sin(p1)) + abs(z + ZMAX))
r
g 10
printf "V07 r1g10 energy %.17g\n", total_energy
printf "V07 r1g10 area %.17g\n", total_area
printf "V07 r1g10 vertices %g\n", vertex_count
printf "V07 r1g10 edges %g\n", edge_count
printf "V07 r1g10 facets %g\n", facet_count
printf "V07 r1g10 on_c1 %g\n", count(vertices where on_constraint 1, 1)
printf "V07 r1g10 on_c2 %g\n", count(vertices where on_constraint 2, 1)
printf "V07 r1g10 on_b1 %g\n", count(vertices where on_boundary 1, 1)
printf "V07 r1g10 c1_residual %.17g\n", max(vertices where on_constraint 1, abs(z - ZMAX))
printf "V07 r1g10 c2_residual %.17g\n", max(vertices where on_constraint 2, abs(x^2 + y^2 - RMAX^2))
printf "V07 r1g10 b1_residual %.17g\n", max(vertices where on_boundary 1, abs(x - RMAX*cos(p1)) + abs(y - RMAX*sin(p1)) + abs(z + ZMAX))
r
g 20
printf "V07 r2g20 energy %.17g\n", total_energy
printf "V07 r2g20 area %.17g\n", total_area
printf "V07 r2g20 vertices %g\n", vertex_count
printf "V07 r2g20 edges %g\n", edge_count
printf "V07 r2g20 facets %g\n", facet_count
printf "V07 r2g20 on_c1 %g\n", count(vertices where on_constraint 1, 1)
printf "V07 r2g20 on_c2 %g\n", count(vertices where on_constraint 2, 1)
printf "V07 r2g20 on_b1 %g\n", count(vertices where on_boundary 1, 1)
printf "V07 r2g20 c1_residual %.17g\n", max(vertices where on_constraint 1, abs(z - ZMAX))
printf "V07 r2g20 c2_residual %.17g\n", max(vertices where on_constraint 2, abs(x^2 + y^2 - RMAX^2))
printf "V07 r2g20 b1_residual %.17g\n", max(vertices where on_boundary 1, abs(x - RMAX*cos(p1)) + abs(y - RMAX*sin(p1)) + abs(z + ZMAX))
q
q
