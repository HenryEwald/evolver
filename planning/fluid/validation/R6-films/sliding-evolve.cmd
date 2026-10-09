printf "R0_COUNTS %d %d\n", sum(edge where on_boundary 1 or on_boundary 2,1), sum(vertex where on_boundary 1 or on_boundary 2,1)
printf "R0_LENGTH %.17g\n", max(edge ee where on_boundary 1 or on_boundary 2,ee.length)
printf "R0_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
r
printf "R1_COUNTS %d %d\n", sum(edge where on_boundary 1 or on_boundary 2,1), sum(vertex where on_boundary 1 or on_boundary 2,1)
printf "R1_LENGTH %.17g\n", max(edge ee where on_boundary 1 or on_boundary 2,ee.length)
printf "R1_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
r
printf "R2_COUNTS %d %d\n", sum(edge where on_boundary 1 or on_boundary 2,1), sum(vertex where on_boundary 1 or on_boundary 2,1)
printf "R2_LENGTH %.17g\n", max(edge ee where on_boundary 1 or on_boundary 2,ee.length)
printf "R2_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
g 20
printf "SLIDING_SOLVED_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
check
q
q
