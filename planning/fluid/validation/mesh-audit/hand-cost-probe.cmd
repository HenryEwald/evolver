t0 := 0;
tm := { t0 := clock; g 20; printf "G20 %.3f s  energy %.12f F %d\n", clock-t0, total_energy, facet_count; }
r; r; r; r; r; u; g 5;
printf "native:\n"; tm;
q
q
