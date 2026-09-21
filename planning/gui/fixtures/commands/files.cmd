// Phase 19 fixture: the export forms the Files panel drives, run in the plain
// CLI so the GUI route and the terminal route can be compared directly.
// Run from a scratch directory:
//     evolver -p1 -f <this file> <repo>/fe/cube.fe
g 5

// The three formats whose command carries its own file name.
postscript "files-fixture.eps"
ooglfile "files-fixture-oogl"          // the engine appends .quad
binary_off_file "files-fixture.boff"

// The engine's own graphics output menu. The quoted letter is always the
// built-in P, and the two lines after it are the menu choice and the file
// name the engine prompts for. `'P' 6` would mean "run P six times".
'P'
6
files-fixture.off

// A runtime snapshot is a different thing from an export: it is the surface.
dump "files-fixture.dmp"

printf "FILES %.17g\n", total_energy
q
q
