t0 := 0;
tm := { t0 := clock; g 20; printf "G20 %.3f s  energy %.12f F %d\n", clock-t0, total_energy, facet_count; }
fluid_solve;
tm;
unset facet quantity tension_update_Water;
printf "no tension_update:\n"; tm;
unset vertex constraint 2; unset edge constraint 2; unset facet constraint 2;
printf "no guard:\n"; tm;
unset facet quantity gravity_Water; unset edge quantity gravity_wall_Water_Plate_1; set body[1] density 1; gravity_constant := 1;
printf "native gravity:\n"; tm;
q
q
