define vertex attribute vertex_order_key real
define edge attribute edge_order_key real
define facet attribute facet_order_key real
define body attribute body_order_key real
define facetedge attribute facetedge_order_key real
gogo_21ac1 := { g; recalc; U; }
printf "21ac1 start %.15g\n", total_energy
g
printf "21ac1 g %.15g\n", total_energy
U
printf "21ac1 cg %d\n", (conj_grad)
U 2
printf "21ac1 cg %d\n", (conj_grad)
conj_grad off
conj_grad
printf "21ac1 cg %d\n", (conj_grad)
autodisplay
printf "21ac1 autodisplay %d\n", (autodisplay)
autodisplay off
r 2
printf "21ac1 vertices %d\n", vertex_count
quiet on
g 2
quiet off
recalc
printf "21ac1 quiet %.15g\n", total_energy
hessian_seek
printf "21ac1 seek %.15g\n", total_energy
gogo_21ac1
printf "21ac1 command %.15g %d\n", total_energy, (conj_grad)
set vertex vertex_order_key -x-y-z
set edge edge_order_key id
set facet facet_order_key id
set body body_order_key id
set facetedge facetedge_order_key id
reorder_storage
recalc
printf "21ac1 reordered %.15g %d\n", total_energy, vertex_count
clipped
printf "21ac1 done\n"
