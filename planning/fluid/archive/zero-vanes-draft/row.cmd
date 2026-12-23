fluid_prepare(0.8);
fluid_relax(2000); fluid_polish(1500); fluid_sectorcheck(); fluid_audit_print();
printf "ROW E=%.10g V=%.10g zl=%.6g yl=%.6g xl=%.6g facets=%d\n", total_energy, body[1].volume, (0-moment_Gas_z.value)/(fluid_tank_volume-body[1].volume), (0-moment_Gas_y.value)/(fluid_tank_volume-body[1].volume), (0-moment_Gas_x.value)/(fluid_tank_volume-body[1].volume), facet_count;
q
q
