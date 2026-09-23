// V08-04 shared script for the simplex representatives: identical commands
// for the generated (or re-emitted) and the handwritten model.  Each stage
// prints the energy, element counts and body 1 volume (%.17g).
printf "V08S load energy %.17g\n", total_energy
printf "V08S load vertices %g\n", vertex_count
printf "V08S load edges %g\n", edge_count
printf "V08S load facets %g\n", facet_count
printf "V08S load volume %.17g\n", body[1].volume
g 5
printf "V08S g5 energy %.17g\n", total_energy
printf "V08S g5 volume %.17g\n", body[1].volume
r
g 5
printf "V08S r1g5 energy %.17g\n", total_energy
printf "V08S r1g5 vertices %g\n", vertex_count
printf "V08S r1g5 edges %g\n", edge_count
printf "V08S r1g5 facets %g\n", facet_count
printf "V08S r1g5 volume %.17g\n", body[1].volume
