// Surface Evolver GUI session for the plain CLI (V13).
// Written 2026-10-03T03:36:45Z UTC.
// Run it from this directory with:
//     evolver -f v14-session.cmd v14.fe
// v14.fe is the Author model document, applied from C:\Users\Henry\Documents\evolver\planning\gui\validation\21ag-timing-acceptance-final\v14-model.fe, byte for byte.
// Every line below is a command the session sent after loading it, in order;
// each program Run reads the program file it ran.
// Engine options in the GUI: -p1
// Commands: 3; commented out: 0.

read "v14.cmd"
g 2
printf "V14 typed %.15g %.15g\n", total_energy, half(total_energy)
