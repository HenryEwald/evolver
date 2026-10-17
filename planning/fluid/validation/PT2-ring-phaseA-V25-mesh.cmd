// PT2 ring Phase A V25 mesh study from one selected state: one global
// refinement, upkeep scaled to four times the facets, relax and audit.
// Settings: PT2-ring-phaseA-V25-settings.md.
start_label := sprintf "%s-mesh",seed_name;
sectorcheck(); report();
mesh_target := 4*mesh_target;
r; relax(3000); sectorcheck(); report();
dump sprintf "%s.dmp",run_prefix;
