printf "GATE start energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
fluid_solve;
printf "GATE solve energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
g 500;
printf "GATE settle energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
g 500;
printf "GATE final energy %.17g volume %.17g target %.17g vertices %d facets %d\n", total_energy, body[1].volume, body[1].target, vertex_count, facet_count;
q
q
