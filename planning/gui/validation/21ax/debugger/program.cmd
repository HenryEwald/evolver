// 21ax breakpoint fixture
pp := {
  printf "first %g\n", total_energy;
  g 2;
  printf "second %g\n", total_energy;
  g 1;
  printf "third\n";
}
qq := { printf "outer\n"; pp; printf "outer done\n"; }
