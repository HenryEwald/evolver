// ellipse-tube-sweep.cmd -- volume continuation for body 1 of fe/ellipse-tube.fe.
// vsweep(factor, nsteps) scales the target volume by factor each step,
// re-converges, runs the gap-free stability probe and prints one VSWEEP line
// (V* = V/Lref^3, E* = E/Lref^2, pressure, negative eigenvalue count).
// Read it after the starting shape exists: it converts to named quantities.
//   read "fe/ellipse-tube-sweep.cmd"
// then, for example, vsweep(0.9, 5).
convert_to_quantities
Lref := sqrt(a_e*b_e)
stab := { gap_constant := 0; set gap_quant info_only; g 5;
          eigenprobe 0; set gap_quant energy; gap_constant := 1; g 5 }
procedure vsweep(real factor, integer nsteps)
{ local ii;
  for ( ii := 1 ; ii <= nsteps ; ii += 1 )
  { set body[1] target factor*body[1].target;
    g 100; V 2; g 200;
    stab;
    printf "VSWEEP %d V* %.10g E* %.10g p %.10g neg %d\n", ii,
      body[1].volume/Lref^3, total_energy/Lref^2, body[1].pressure, eigen_neg;
  }
}
