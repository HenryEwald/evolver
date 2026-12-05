// Plan step 6 per-step cost, as the audit's section 3 template probe:
// the generated solve, then 20 g steps three times on the solved mesh.
fluid_solve;
printf "SOLVED E %.17g F %d V %.17g P %.17g\n", total_energy, facet_count, body[1].volume, body[1].pressure;
t0 := 0;
tm := { t0 := clock; g 20; printf "G20 %.3f s energy %.17g F %d\n", clock-t0, total_energy, facet_count; }
tm; tm; tm;
q
q
