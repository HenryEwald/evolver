set edge constraint 1 where not fixed;
set facet constraint 1;
sectorcheck(); report();
V 3; u 3;
sectorcheck(); report();
dump ".sdd/tank/phaseA-v16/average-with-tank.dmp";
q
q
