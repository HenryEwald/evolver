// Phase-18 CLI reproduction. Run from the directory holding the fixtures:
//   evolver -p1 -f <this file> <abs path>/fe/cube.fe
// It reads the same nested command files the GUI acceptance run uses, so the
// editor's Run file route and the plain CLI execute identical source.
read "main.cmd"
phase18_set(2.5)
printf "PHASE18 %.17g\n", phase18_value
read "bad-main.cmd"
printf "PHASE18-AFTER %.17g\n", phase18_value
q
q
