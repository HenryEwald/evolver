sectorcheck(); report();
g 1;
sectorcheck(); report();
hessian_normal on;
eigenprobe -1e-6;
eigenprobe 0;
eigenprobe 1e-6;
ritz(-0.01,6);
printf "STABILITY,%.12g\n",last_eigenvalue;
sectorcheck(); report();
dump ".sdd/tank/phaseA-v18/v22-stability.dmp";
q
q
