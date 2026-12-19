// Surface Evolver GUI history script
// Written 2026-12-13T18:53:36Z UTC
// Run with evolver -f <this file> <starting model>.
// Model: C:/Users/Henry/Documents/evolver/fe/cube.fe
// Engine options: -p1
// Applied input rows: 19
// [not replayed: audit only] autodisplay on
// [not replayed: private engine] { printf "SWEEP_BEGIN_3baed0d284bd4e3784ff237e82bf3be2\n"; fluid_sweep(); printf "SWEEP_END_3baed0d284bd4e3784ff237e82bf3be2\n"; }
go 5
print 401
postscript "C:/Users/Henry/Documents/evolver/planning/gui/validation/camera-local-2026-12-13/files/files work/view A.eps"
ooglfile "C:/Users/Henry/AppData/Local/Temp/ev-FNPojG/oogl base"
binary_off_file "C:/Users/Henry/AppData/Local/Temp/ev-FNPojG/movie.boff"
'P'
6
C:\Users\Henry\Documents\evolver\planning\gui\validation\camera-local-2026-12-13\files\files work\mesh.off
'P'
4
C:\Users\Henry\Documents\evolver\planning\gui\validation\camera-local-2026-12-13\files\files work\tri file.tri
'P'
5
C:\Users\Henry\AppData\Local\Temp\ev-FNPojG\s
'P'
0
dump "C:/Users/Henry/Documents/evolver/planning/gui/validation/camera-local-2026-12-13/files/files work/surface.dmp"
postscript "C:/Users/Henry/Documents/evolver/planning/gui/validation/camera-local-2026-12-13/files/files work/view B.eps"
postscript "C:/Users/Henry/Documents/evolver/planning/gui/validation/camera-local-2026-12-13/files/files work/view A restored.eps"
printf "REPLAY %.17g\n", total_energy
printf "MESH %d %d %d %.17g\n",vertex_count,edge_count,facet_count,body[1].volume-body[1].target
