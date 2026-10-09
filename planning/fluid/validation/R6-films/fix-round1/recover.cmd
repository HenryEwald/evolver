ribiere on
conj_grad on
{
recovery_previous := 0;
recovery_steps := 0;
do {
recovery_previous := total_energy;
g;
recovery_steps := recovery_steps + 1
} while (recovery_steps < 10000 and (recovery_steps < 20 or abs(recovery_previous-total_energy) > 1e-10) and breakflag == 0)
}
printf "RECOVERED_ENERGY %.17g\n", total_energy
printf "RECOVERED_COUNTS %d %d %d %d\n", vertex_count, edge_count, facet_count, body_count
printf "RECOVERED_RING_RESIDUAL %.17g\n", max(vertex vv where on_boundary 1 or on_boundary 2,abs(sqrt(vv.x^2+vv.y^2)-1)+abs(abs(vv.z)-0.55))
printf "RECOVERED_ENERGY_DELTA %.17g STEPS %d\n", abs(recovery_previous-total_energy), recovery_steps
check
