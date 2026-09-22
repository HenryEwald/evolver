printf "V05 BEFORE %.17g %.17g %d %d %d %d\n",total_energy,body[1].volume,vertex_count,edge_count,facet_count,body_count
g 10
printf "V05 EVOLVED %.17g %.17g\n",total_energy,body[1].volume
r
printf "V05 REFINED %d %d %d %d\n",vertex_count,edge_count,facet_count,body_count
q
q
