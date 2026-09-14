smoke_initial_energy := total_energy
g 10
r
g 10
printf "Smoke energy: %.15g -> %.15g\n", smoke_initial_energy, total_energy
if total_energy > 0 and total_energy < smoke_initial_energy then printf "EVOLVER_SMOKE_OK\n"
q
q
