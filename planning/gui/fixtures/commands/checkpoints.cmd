// Phase 20 fixture, part 1: take the checkpoint. A GUI checkpoint is the
// engine's own `dump` plus a manifest, so what the plain CLI can reproduce is
// exactly the dump - and that is the whole of the restore fidelity.
// Run from a scratch directory:
//     evolver -p1 -x -f <this file> <repo>/fe/cube.fe
// then part 2 on the dump this writes:
//     evolver -p1 -x -f checkpoints-restore.cmd checkpoint-fixture.dmp
g 10
r
g 10

printf "CHECKPOINT %.17g\n", total_energy
printf "COUNTS %g %g %g %g\n", vertex_count, edge_count, facet_count, body_count

dump "checkpoint-fixture.dmp"
q
q
