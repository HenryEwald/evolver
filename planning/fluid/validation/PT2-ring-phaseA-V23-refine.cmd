r;
g 10;
sectorcheck(); report();
hessian_normal on;
eigenprobe 0;
ritz(-0.0025,6);
printf "STABILITY,%.12g\n",last_eigenvalue;
sectorcheck(); report();
dump ".sdd/tank/phaseA-v18/v23-refine.dmp";
q
q
