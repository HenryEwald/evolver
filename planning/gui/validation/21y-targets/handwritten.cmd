// 21x-targets handwritten reference: other spellings and spacing
QVol.Target := 0.75
QArea.Modulus := 3
qarea . modulus *= 2
qvol.TOLERANCE := 0.001
qvol.volconst:=0.25
ELEN.modulus  :=  4
opt21.pdelta := 0.02
opt21.scale := 5
side21.pdelta := 0.3
side21.PScale += 2
printf "21x-targets %g %g %g %g %g %g %g %g %g\n", qvol.target, qarea.modulus, qvol.tolerance, qvol.volconst, elen.modulus, opt21.pdelta, opt21.pscale, side21.pdelta, side21.pscale
