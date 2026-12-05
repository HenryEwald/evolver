// Plan step 6: fixed-scale steps (m 0.001) separate the integrand from the line search.
recalc
m 0.001
printf "FS 0 %.17g %.17g\n", total_energy, body[1].pressure
g 1
printf "FS 1 %.17g %.17g\n", total_energy, body[1].pressure
g 1
printf "FS 2 %.17g %.17g\n", total_energy, body[1].pressure
g 3
printf "FS 5 %.17g %.17g\n", total_energy, body[1].pressure
g 15
printf "FS 20 %.17g %.17g\n", total_energy, body[1].pressure
q
q
