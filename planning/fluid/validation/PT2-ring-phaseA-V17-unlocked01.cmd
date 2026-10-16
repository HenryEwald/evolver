unset vertex constraint xpos;
unset edge constraint xpos;
unset facet constraint xpos;
unset vertex constraint xneg;
unset edge constraint xneg;
unset facet constraint xneg;
unset vertex constraint ypos;
unset edge constraint ypos;
unset facet constraint ypos;
unset vertex constraint yneg;
unset edge constraint yneg;
unset facet constraint yneg;
setfill(0.1); relax(600); sectorcheck(); report();
dump ".sdd/tank/phaseA-v17/unlocked01.dmp";
q
q
