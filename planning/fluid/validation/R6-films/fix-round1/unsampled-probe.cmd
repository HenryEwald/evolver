printf "CONTACTS %d\n", sum(vertex where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4 or on_boundary 5,1)
printf "UNBOUND_RIM %d\n", sum(edge where valence == 1 and not on_boundary 1 and not on_boundary 2 and not on_boundary 3 and not on_boundary 4 and not on_boundary 5,1)
printf "JOINT_RESIDUAL %.17g\n", min(vertex vv,sqrt((vv.x-0.1)^2+vv.y^2+vv.z^2))
printf "JOINT_FIXED %d\n", sum(vertex vv where abs(vv.x-0.1)<1e-12 and abs(vv.y)<1e-12 and abs(vv.z)<1e-12 and vv.fixed,1)
printf "FIXED_RIM %d\n", sum(edge where valence == 1 and fixed,1)
printf "AREA %.17g\n", total_area
check
r
r
g 10
printf "REFINED_CONTACTS %d\n", sum(vertex where on_boundary 1 or on_boundary 2 or on_boundary 3 or on_boundary 4 or on_boundary 5,1)
printf "REFINED_UNBOUND_RIM %d\n", sum(edge where valence == 1 and not on_boundary 1 and not on_boundary 2 and not on_boundary 3 and not on_boundary 4 and not on_boundary 5,1)
printf "REFINED_JOINT_RESIDUAL %.17g\n", min(vertex vv,sqrt((vv.x-0.1)^2+vv.y^2+vv.z^2))
printf "REFINED_JOINT_FIXED %d\n", sum(vertex vv where abs(vv.x-0.1)<1e-12 and abs(vv.y)<1e-12 and abs(vv.z)<1e-12 and vv.fixed,1)
printf "REFINED_FIXED_RIM %d\n", sum(edge where valence == 1 and fixed,1)
printf "REFINED_AREA %.17g\n", total_area
check
q
q
