define vertex attribute probevalue real[2]
define edge attribute probeedge integer
define arrone real[2]
arrone[1] := 2
arrone[2] := 3
define arrtwo real[2]
arrtwo := 2*arrone
printf "array %g %g\n",arrtwo[1],arrtwo[2]
define arrsum real[2]
arrsum := arrone + arrtwo
printf "array sum %g %g\n",arrsum[1],arrsum[2]
