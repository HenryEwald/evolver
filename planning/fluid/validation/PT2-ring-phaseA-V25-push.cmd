// PT2 ring Phase A V25 vertical exploration from one saved sweep state.
// PT2-ring-v25.cjs writes a preamble that sets run_dz (+1 vent, -1 outflow)
// and run_prefix, then reads this file. The push (Bond KICK along z, 300
// gradient steps) is added on top of the run's own acceleration.
// Settings: PT2-ring-phaseA-V25-settings.md.
if run_dz > 0 then start_label := sprintf "%s-vent",seed_name
else start_label := sprintf "%s-outflow",seed_name;
sectorcheck(); report();
pushrelax(0,0,run_dz,KICK,300,2000); sectorcheck(); report();
dump sprintf "%s.dmp",run_prefix;
