printf "R1 loaded E %.15g\n", total_energy;
recalc;
printf "R2 recalc E %.15g F %d\n", total_energy, facet_count;
foreach body bb do printf "RBODY %d vol %.15g target %.15g pressure %.12g\n", bb.id, bb.volume, bb.target, bb.pressure;
q
q
