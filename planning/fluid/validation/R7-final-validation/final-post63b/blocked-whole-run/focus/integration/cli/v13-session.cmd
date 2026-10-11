// Surface Evolver GUI session for the plain CLI (V13).
// Written 2026-10-10T22:22:59Z UTC.
// Run it from this directory with:
//     evolver -f v13-session.cmd v13.fe
// v13.fe is the Author model document, applied from C:\Users\Henry\Documents\evolver\build-21-gui\r7-final-focus-post63b\integration\v13-model.fe, byte for byte.
// Every line below is a command the session sent after loading it, in order;
// each program Run reads the program file it ran.
// Engine options in the GUI: -p1
// Commands: 4; commented out: 1.

read "v13-run-1.cmd"
g 3
// [not replayed: the engine reported an error] relax(3)
printf "V13 typed %.15g %.15g\n", total_energy, total_area
read "v13.cmd"
