// Diagnostic continuation after failed preparation; not a fresh accepted row.
sectorcheck(); report();
relax(600);
sectorcheck(); report();
printf "MAINT,%d,%d\n",mesh_passes,mesh_budget;
dump ".sdd/tank/phaseA-v18/settle.dmp";
q
q
