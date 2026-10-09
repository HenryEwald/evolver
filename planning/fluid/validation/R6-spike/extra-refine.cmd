// R6 extra evidence (not the gate): the gate schedule, then one more refine.
read "planning/fluid/validation/R6-spike/schedule.cmd"
r; g 10; printf "STEP r4+g10\n"; report;
g 100; printf "STEP r4+g110\n"; report;
