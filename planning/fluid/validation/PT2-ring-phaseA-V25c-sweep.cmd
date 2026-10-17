// PT2 ring Phase A V25c fill sweep for one seed and one Bond number: the
// V25 rows plus a normal-motion polish after each capped relax.
// PT2-ring-v25.cjs writes a preamble that sets run_bond (Bond number along
// +y), run_up (0: fills 0.80 down to 0.20; 1: 0.20 up to 0.80), run_prepare
// (1: refine and relax a fresh seed at fill 0.80) and run_prefix (dump
// path), then reads this file. Settings: PT2-ring-phaseA-V25-settings.md.
procedure v25row()
{
  start_label := seed_name;
  relax(2000); polish(1500); sectorcheck(); report();
  start_label := sprintf "%s-shake",seed_name;
  pushrelax(1,0,0,0.1,30,1500); polish(1500); sectorcheck(); report();
  dump sprintf "%s-f%.2f.dmp",run_prefix,FILL;
}
if run_prepare then {
  start_label := seed_name; gomesh; setfill(0.80);
  if run_bond != 0 then rampbond(run_bond); };
v25row();
for (kk := 1; kk <= 12; kk += 1) {
  setfill(run_up ? 0.20+0.05*kk : 0.80-0.05*kk); v25row(); };
