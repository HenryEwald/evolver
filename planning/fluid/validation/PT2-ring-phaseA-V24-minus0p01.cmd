sectorcheck(); report();
set vertex y y+(-0.01)*y^2 where not fixed;
recalc;
sectorcheck(); report();
dump ".sdd/tank/phaseA-v18/v24-minus0p01.dmp";
q
q
