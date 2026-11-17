// RV-15 probe, fed on stdin to: evolver -x v13.dmp (the "rot" run; the "ctl" run omits the three rotation lines)
procedure where_is() { local sx; local sy; local nn; sx := 0; sy := 0; nn := 0; foreach vertex vv where on_constraint 1 do { sx += vv.x; sy += vv.y; nn += 1 }; printf "probe angle_deg %.6f energy %.12f\n", atan2(sy/nn, sx/nn)*180/pi, total_energy; }
where_is();
rot := 8*pi/180;
foreach vertex vv do { xx := vv.x*cos(rot) - vv.y*sin(rot); yy := vv.x*sin(rot) + vv.y*cos(rot); set vv.x xx; set vv.y yy };
recalc;
conj_grad on;
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
g 500; where_is();
