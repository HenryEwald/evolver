printf "CHAIN_AREA %.17g\n", total_area
printf "CHAIN_CONTACTS %d\n", sum(vertex where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4,1)
printf "CHAIN_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4,abs(vv.y))
printf "CHAIN_B1 %.17g\n", max(vertex vv where on_boundary 1,abs(vv.z))
printf "CHAIN_B2 %.17g\n", max(vertex vv where on_boundary 2,abs(vv.x-1))
printf "CHAIN_B3 %.17g\n", max(vertex vv where on_boundary 3,abs(vv.z-1))
printf "CHAIN_B4 %.17g\n", max(vertex vv where on_boundary 4,abs(vv.x+1))
check
r
printf "CHAIN_REFINED_AREA %.17g\n", total_area
printf "CHAIN_REFINED_CONTACTS %d\n", sum(vertex where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4,1)
printf "CHAIN_REFINED_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4,abs(vv.y))
printf "CHAIN_REFINED_B1 %.17g\n", max(vertex vv where on_boundary 1,abs(vv.z))
printf "CHAIN_REFINED_B2 %.17g\n", max(vertex vv where on_boundary 2,abs(vv.x-1))
printf "CHAIN_REFINED_B3 %.17g\n", max(vertex vv where on_boundary 3,abs(vv.z-1))
printf "CHAIN_REFINED_B4 %.17g\n", max(vertex vv where on_boundary 4,abs(vv.x+1))
r
g 10
printf "CHAIN_SETTLED_AREA %.17g\n", total_area
printf "CHAIN_CORNER0 %.17g\n", min(vertex vv,sqrt((vv.x+1)^2+vv.y^2+vv.z^2))
printf "CHAIN_CORNER1 %.17g\n", min(vertex vv,sqrt((vv.x-1)^2+vv.y^2+vv.z^2))
printf "CHAIN_CORNER2 %.17g\n", min(vertex vv,sqrt((vv.x-1)^2+vv.y^2+(vv.z-1)^2))
printf "CHAIN_CORNER3 %.17g\n", min(vertex vv,sqrt((vv.x+1)^2+vv.y^2+(vv.z-1)^2))
printf "CHAIN_SETTLED_B1 %.17g\n", max(vertex vv where on_boundary 1,abs(vv.z))
printf "CHAIN_SETTLED_B2 %.17g\n", max(vertex vv where on_boundary 2,abs(vv.x-1))
printf "CHAIN_SETTLED_B3 %.17g\n", max(vertex vv where on_boundary 3,abs(vv.z-1))
printf "CHAIN_SETTLED_B4 %.17g\n", max(vertex vv where on_boundary 4,abs(vv.x+1))
check
q
q
