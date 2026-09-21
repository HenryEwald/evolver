g 10
r
g 10
set scale 0.037
scale_limit := 0.25
gravity_constant := 0.5
check_increase on
view_matrix[1][4] := 0.125
view_matrix[2][2] := 0.75
check
dump "audit.dmp"
printf "ENERGY %.17g
", total_energy
printf "AREA %.17g
", total_area
printf "SCALE %.17g
", scale
printf "SCALELIMIT %.17g
", scale_limit
printf "GRAVITY %.17g
", gravity_constant
printf "VOLUME %.17g
", body[1].volume
printf "TARGET %.17g
", body[1].target
printf "PRESSURE %.17g
", body[1].pressure
printf "COUNTS %d %d %d %d
", vertex_count, edge_count, facet_count, body_count
printf "VIEW %.17g %.17g
", view_matrix[1][4], view_matrix[2][2]
printf "CHECKINC %d
", check_increase
printf "X1 %.17g
", vertex[1].x
printf "DIAGNOSTIC %d
", check_count
q
q
