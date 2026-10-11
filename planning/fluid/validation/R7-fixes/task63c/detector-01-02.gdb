set pagination off
set confirm off
run
bt 40
info registers
x/32gx $rbx
x/16i $pc-16
continue
bt 40
info registers
continue
