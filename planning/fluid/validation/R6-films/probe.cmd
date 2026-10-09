printf "PROBE_ENERGY %.17g\n", total_energy
printf "PROBE_COUNTS %d %d %d %d\n", vertex_count, edge_count, facet_count, body_count
printf "PROBE_RING %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2, abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
printf "PROBE_EDGE %.17g\n", max(edge ee where on_boundary 1 or on_boundary 2, ee.length)
check
q
q
