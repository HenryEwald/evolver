target_tolerance := 1e-7;
volgrads_every on;
gomesh;
sectorcheck(); report();
setbond(0.3);
csvfile := ".sdd/tank/phaseA-v16/bo03.csv";
csvheader;
sectorcheck(); report();
dump ".sdd/tank/phaseA-v16/bo03-mesh.dmp";
setfill(0.80); relax(600); sectorcheck(); report();
dump ".sdd/tank/phaseA-v16/bo03-f0.80.dmp";
setfill(0.75); relax(600); sectorcheck(); report();
setfill(0.70); relax(600); sectorcheck(); report();
setfill(0.65); relax(600); sectorcheck(); report();
setfill(0.60); relax(600); sectorcheck(); report();
setfill(0.55); relax(600); sectorcheck(); report();
setfill(0.50); relax(600); sectorcheck(); report();
dump ".sdd/tank/phaseA-v16/bo03-f0.50.dmp";
setfill(0.45); relax(600); sectorcheck(); report();
setfill(0.40); relax(600); sectorcheck(); report();
setfill(0.35); relax(600); sectorcheck(); report();
setfill(0.30); relax(600); sectorcheck(); report();
setfill(0.25); relax(600); sectorcheck(); report();
setfill(0.20); relax(600); sectorcheck(); report();
dump ".sdd/tank/phaseA-v16/bo03-f0.20.dmp";
q
q
