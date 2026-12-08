g 200
printf "GATE ENERGY %.17g\n", total_energy
foreach body bb do printf "GATE VOLUME %d %.17g\n", bb.id, bb.volume
q
q
