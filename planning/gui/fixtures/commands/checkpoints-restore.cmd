// Phase 20 fixture, part 2: restore the checkpoint. The dump written by
// `checkpoints.cmd` is loaded as an ordinary datafile in a fresh process, and
// the two printed numbers are compared. Counts come back identical; the energy
// moves by about 1e-15 relative, because `src/dump.c` writes a coordinate as
// `%17.15g` and a double needs 17 significant digits. That bound is the
// checkpoint contract the GUI reports (D-060).
//     evolver -p1 -x -f <this file> checkpoint-fixture.dmp
printf "RESTORED %.17g\n", total_energy
printf "COUNTS %g %g %g %g\n", vertex_count, edge_count, facet_count, body_count
q
q
