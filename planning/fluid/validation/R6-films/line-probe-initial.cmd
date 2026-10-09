printf "CHAIN_AREA %.17g\n", total_area
printf "CHAIN_CONTACTS %d\n", sum(vertex where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4,1)
printf "CHAIN_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4,abs(vv.y)+min(abs(vv.x+1),min(abs(vv.x-1),min(abs(vv.z),abs(vv.z-1)))))
check
r
printf "CHAIN_REFINED_AREA %.17g\n", total_area
printf "CHAIN_REFINED_CONTACTS %d\n", sum(vertex where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4,1)
printf "CHAIN_REFINED_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4,abs(vv.y)+min(abs(vv.x+1),min(abs(vv.x-1),min(abs(vv.z),abs(vv.z-1)))))
check
q
q
