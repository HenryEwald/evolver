// PT2 ring Phase A V25c fresh upward sweep: the V25-up rows plus a
// normal-motion polish after each capped relax.
// Same rows as PT2-ring-phaseA-V25c-sweep.cmd, but the seed is
// refined at its own volume, filled to 0.20 and swept up to 0.80, so lobes
// that collapse when started at 0.80 can be followed from where they exist.
// Preamble sets run_bond and run_prefix. Settings: PT2-ring-phaseA-V25-settings.md.
procedure v25row()
{
  start_label := seed_name;
  relax(2000); polish(1500); sectorcheck(); report();
  start_label := sprintf "%s-shake",seed_name;
  pushrelax(1,0,0,0.1,30,1500); polish(1500); sectorcheck(); report();
  dump sprintf "%s-f%.2f.dmp",run_prefix,FILL;
}
start_label := seed_name; gomesh; setfill(0.20);
if run_bond != 0 then { rampbond(run_bond); };
// Settle the large fill ramp before the first row (V25c).
relax(3000); polish(3000);
v25row();
for (kk := 1; kk <= 12; kk += 1) {
  setfill(0.20+0.05*kk); v25row(); };
