// V09 handwritten evolve/refine/report sequence for fe/cube.fe.
// Written independently of the program editor, the way a user types it at
// the prompt; the gate compares its output with the generated program's.
g 5
e_first := total_energy
r
g 10
e_drop := e_first - total_energy
printf "V09 energy %.17g drop %.17g\n", total_energy, e_drop
printf "V09 counts %d %d %d\n", vertex_count, edge_count, facet_count
v
e_drop *= 2
print e_drop / e_first
