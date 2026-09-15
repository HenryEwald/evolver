printf "NATIVE fixture=cube stage=load energy=%.17g\n",total_energy
c
v
C
g 10
printf "NATIVE fixture=cube stage=g10 energy=%.17g\n",total_energy
c
v
C
r
g 10
printf "NATIVE fixture=cube stage=refine_g10 energy=%.17g\n",total_energy
c
v
C
dump "planning/gui/validation/native-cube.dmp"
q
q
