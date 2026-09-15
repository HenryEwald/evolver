printf "BASELINE fixture=simplex3 stage=load energy=%.17g\n",total_energy
c
C
g 10
printf "BASELINE fixture=simplex3 stage=g10 energy=%.17g\n",total_energy
c
C
r
g 10
printf "BASELINE fixture=simplex3 stage=refine_g10 energy=%.17g\n",total_energy
c
C
q
q
