# Task 62b native evidence

Requested Qt scale factors are 1, 1.5 and 2. The Windows display is at 150 percent, so actual device pixel ratios are 1.5, 2.25 and 3 respectively. This evidence does not cover DPR 1 or a 100-percent display. Native renderer: NVIDIA GeForce RTX 4080 SUPER/PCIe/SSE2; OpenGL 4.6.0 NVIDIA 591.86; Windows Qt 6.8.3 / MinGW-w64 GCC 13.1.0. Engine and CLI: build-native, TDM-GCC 10.3.

R4 sketch-tools and R5 design-commands each run their scale children serially and require child exit 0. R6 fluid-walls uses separate serial native runs at factors 1.5 and 2. Final route summary is routes.txt; scaled R6 results are fluid-walls-scales.txt. Raw checks, stdout/stderr, full-window captures and native CLI replay transcripts are in routes/. A composited capture adds the QOpenGLWidget framebuffer and existing overlays to the full window capture; both originals are retained.

R6 captures show the actual Front view. No isometric-camera PASS is claimed: the route QAction trigger did not change that view. Properties is raised, widened and scrolled to expose its real role control; actual logical dimensions/DPR are logged before each capture. Task 63 owns visual presentation and approval, and may request depth detail or additional display settings.

Physics schedules/tolerances were unchanged. Fresh CLI replay agrees with GUI energy at relative tolerance 1e-12; this proves replay consistency, not a new accepted physics family. Catenoid and Constraint drop reach the existing 2000-step cap without satisfying their configured energy-change tolerances. D-178 experimental labels and physics deferrals remain authoritative.

Initial failures are retained in initial-routes/, red unit logs and red-design-commands/. The first runner attempt had null process exit values and was interrupted; a harmless independent exit-0/7 probe identified the PowerShell redirected-process Handle requirement. Subsequent failed capture attempts correctly recorded exit 1. No interrupted attempt or raw PASS-only transcript is labeled gate PASS.
