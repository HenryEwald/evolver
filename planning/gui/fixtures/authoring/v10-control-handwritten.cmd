// V10 handwritten control-flow and element-scope script for fe/cube.fe.
// Written independently of the GUI emitter, with different spelling and
// layout (single letters, one-line bodies, no braces where the grammar
// allows none, other element names), so a comparison checks order, scope and
// effects rather than text.
counter := 0
{ g 1; counter += 1 } 3
if total_energy > 5.5 then printf "V10 high %.10f\n", total_energy else printf "V10 low %.10f\n", total_energy
while counter < 10 do { counter := counter + 1; if counter == 6 then break }
do counter := counter - 1 while counter > 2
for ( kk := 0 ; kk < 4 ; kk := kk + 1 ) { if kk == 1 then continue; printf "V10 kk %g counter %g\n", kk, counter }
foreach vertex vt where z > 0.5 do { vt.z := vt.z * 1.05; printf "V10 v %d z %.10f\n", vt.id, vt.z }
foreach facet f1 where id <= 2 do foreach f1.vertex v2 do { if v2.id > 9 then break 2; printf "V10 f %d v %d\n", f1.id, v2.id }
set facet color red where id <= 4
set edge density 1.2 where id <= 3
refine edge where length > 0.9
fix vertex where z < 0.001
g 5
unfix vertex where z < 0.001
printf "V10 final %.17g %d %d %d\n", total_energy, vertex_count, edge_count, facet_count
print count(facet where color == red, 1)
