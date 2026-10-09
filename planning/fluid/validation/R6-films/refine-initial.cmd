printf "R0 %d %d %.17g %.17g\n", sum(edge where on_boundary 1 or on_boundary 2,1), sum(vertex where on_boundary 1 or on_boundary 2,1), max(edge ee where on_boundary 1 or on_boundary 2,ee.length), max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
r
printf "R1 %d %d %.17g %.17g\n", sum(edge where on_boundary 1 or on_boundary 2,1), sum(vertex where on_boundary 1 or on_boundary 2,1), max(edge ee where on_boundary 1 or on_boundary 2,ee.length), max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
r
printf "R2 %d %d %.17g %.17g\n", sum(edge where on_boundary 1 or on_boundary 2,1), sum(vertex where on_boundary 1 or on_boundary 2,1), max(edge ee where on_boundary 1 or on_boundary 2,ee.length), max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
check
q
q
