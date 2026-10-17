fluid_prepare(0.8);
fluid_relax(2000); fluid_polish(1500); fluid_sectorcheck(); fluid_audit_print();
printf "ROW_E %.17g V %.17g target %.17g facets %d\n", total_energy, body[1].volume, body[1].target, facet_count;
printf "ROW_Z %.17g\n", -moment_Gas_z.value/(fluid_tank_volume-body[1].volume);
printf "ROW_Y %.17g\n", -moment_Gas_y.value/(fluid_tank_volume-body[1].volume);
printf "ROW_X %.17g\n", -moment_Gas_x.value/(fluid_tank_volume-body[1].volume);
q
q
