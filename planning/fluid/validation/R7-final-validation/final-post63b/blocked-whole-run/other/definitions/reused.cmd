procedure reused_21y(integer xx) { printf "21y repeat %d\n", xx; }
function real twice_21y(real xx) { return xx * 2; }
reused_21y(3)
printf "21y double %.15g\n", twice_21y(3)
