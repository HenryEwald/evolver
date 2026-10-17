g 1;
sectorcheck(); report();
saddle 0.05;
printf "SADDLE,%.12g,%.12g\n",last_eigenvalue,last_hessian_scale;
sectorcheck(); report();
dump ".sdd/tank/phaseA-v18/v23-saddle.dmp";
q
q
