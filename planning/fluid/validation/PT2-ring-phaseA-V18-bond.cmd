// Diagnostic from the separately settled preparation snapshot.
setbond(0.3);
sectorcheck(); report();
printf "MAINT,%d,%d\n",mesh_passes,mesh_budget;
dump ".sdd/tank/phaseA-v18/bond.dmp";
q
q
