autodisplay off
C
printf "RELEASE_STATE %.17g %d %d %d %d %d\n", total_energy, vertex_count, edge_count, facet_count, body_count, check_count
foreach body bb do printf "RELEASE_BODY %d %.17g %.17g %.17g\n", bb.id, bb.volume, bb.target, bb.pressure
lagrange 2
g 5
C
printf "RELEASE_STATE %.17g %d %d %d %d %d\n", total_energy, vertex_count, edge_count, facet_count, body_count, check_count
foreach body bb do printf "RELEASE_BODY %d %.17g %.17g %.17g\n", bb.id, bb.volume, bb.target, bb.pressure
foreach vertex vv do { printf "RELEASE_VERTEX %d", vv.id; for ( release_axis := 1; release_axis <= space_dimension; release_axis += 1 ) printf " %.17g", vv.x[release_axis]; printf "\n"; }
q
q
