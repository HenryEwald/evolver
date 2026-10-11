printf "21ac2 start %.15g\n", total_energy
wrap_vertex(1,1)
foreach vertex vv where vv.id == 2 do wrap_vertex(vv.id,31)
foreach edge ee where ee.id == 3 do wrap_vertex(ee.vertex[2].id,wrap_inverse(ee.wrap))
foreach vertex vv where vv.id == 5 do wrap_vertex(vv.id,(2 imod 32)*64)
foreach vertex vv where vv.id <= 5 do printf "21ac2 vertex %d %.15g %.15g %.15g\n", vv.id, vv.x, vv.y, vv.z
foreach edge ee where ee.id <= 12 do printf "21ac2 edge %d %d %d %d\n", ee.id, ee.vertex[1].id, ee.vertex[2].id, ee.wrap
foreach body bb do printf "21ac2 body %d %.15g\n", bb.id, bb.volume
printf "21ac2 wrapped %.15g\n", total_energy
g 3
printf "21ac2 evolved %.15g\n", total_energy
printf "21ac2 done\n"
