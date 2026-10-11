printf "V06 w1-parameter generated %.17g\n", (3 + 2) / 4
printf "V06 w1-parameter handwritten %.17g\n", (3+2)/4
printf "V06 w2-volume generated %.17g\n", side ^ 3 / 1.953125
printf "V06 w2-volume handwritten %.17g\n", side^3/1.953125
printf "V06 w3-arith generated %.17g\n", sqrt(side ^ 2 + 1) * pi - atan2(side, 2)
printf "V06 w3-arith handwritten %.17g\n", sqrt(side^2+1)*pi-atan2(side,2)
printf "V06 w4-attributes generated %.17g\n", (vertex[7].x + edge[1].length) * side
printf "V06 w4-attributes handwritten %.17g\n", (vertex[7].x+edge[1].length)*side
printf "V06 w5-aggregate generated %.17g\n", sum(facets where area > 0.1, area)
printf "V06 w5-aggregate handwritten %.17g\n", sum(facets where area>0.1,area)
printf "V06 w6-boolean generated %.17g\n", side >= 1 && !(side == 2) || 0
printf "V06 w6-boolean handwritten %.17g\n", (side>=1 and not (side==2)) or 0
printf "V06 t1-import generated %.17g\n", max(vertices vv where vv.z > 0.5, vv.x + vv.y)
printf "V06 t1-import handwritten %.17g\n", max(vertices vv where vv.z>0.5,vv.x+vv.y)
printf "V06 a1-count generated %.17g\n", count(edges where length > side / 2, 1)
printf "V06 a1-count handwritten %.17g\n", count(edges where length > side/2, 1)
printf "V06 a2-avg generated %.17g\n", avg(bodies, volume / target)
printf "V06 a2-avg handwritten %.17g\n", avg(bodies, volume/target)
printf "V06 a3-binding generated %.17g\n", min(facets ff, ff.area * 2)
printf "V06 a3-binding handwritten %.17g\n", min(facets ff, ff.area*2)
printf "V06 c1-conditional generated %.17g\n", side > 1 ? side : 1 / side
printf "V06 c1-conditional handwritten %.17g\n", side>1 ? side : (1/side)
printf "V06 p1-neg-pow generated %.17g\n", -2 ^ 2
printf "V06 p1-neg-pow handwritten %.17g\n", -(2^2)
printf "V06 p2-pow-neg generated %.17g\n", (-2) ^ 2
printf "V06 p2-pow-neg handwritten %.17g\n", (-2)^2
printf "V06 p3-cmp-right generated %.17g\n", 1 < 2 < 3
printf "V06 p3-cmp-right handwritten %.17g\n", 1<(2<3)
printf "V06 p4-cmp-left generated %.17g\n", (1 < 2) < 3
printf "V06 p4-cmp-left handwritten %.17g\n", (1<2)<3
printf "V06 p5-pow-left generated %.17g\n", 2 ^ 3 ^ 2
printf "V06 p5-pow-left handwritten %.17g\n", (2^3)^2
printf "V06 p6-pow-right generated %.17g\n", 2 ^ (3 ^ 2)
printf "V06 p6-pow-right handwritten %.17g\n", 2^(3^2)
printf "V06 p7-not-eq generated %.17g\n", !(0 == 2)
printf "V06 p7-not-eq handwritten %.17g\n", !0 == 2
printf "V06 p8-eq-not generated %.17g\n", (!0) == 2
printf "V06 p8-eq-not handwritten %.17g\n", (!0)==2
printf "V06 p9-minus-neg generated %.17g\n", 3 - -2
printf "V06 p9-minus-neg handwritten %.17g\n", 3-(-2)
printf "V06 p10-sub-right generated %.17g\n", 10 - (4 - 3)
printf "V06 p10-sub-right handwritten %.17g\n", 10-(4-3)
printf "V06 p11-neg-times generated %.17g\n", -side * 2
printf "V06 p11-neg-times handwritten %.17g\n", (-side)*2
printf "V06 p12-int-ops generated %.17g\n", 7 idiv 2 + 7 imod 3 + 7 mod 4
printf "V06 p12-int-ops handwritten %.17g\n", 7 idiv 2 + 7 imod 3 + 7 % 4
printf "V06 p13-words generated %.17g\n", not 1 or 1 and 0
printf "V06 p13-words handwritten %.17g\n", (!1) || (1 && 0)
printf "V06 p14-cond-else generated %.17g\n", 1 ? 2 : 0 ? 3 : 4
printf "V06 p14-cond-else handwritten %.17g\n", 1 ? 2 : (0 ? 3 : 4)
printf "V06 p15-cond-test generated %.17g\n", (1 ? 0 : 1) ? 5 : 6
printf "V06 p15-cond-test handwritten %.17g\n", (1 ? 0 : 1) ? 5 : 6
printf "V06 p16-cond-in-sum generated %.17g\n", 1 + (0 ? 10 : 20)
printf "V06 p16-cond-in-sum handwritten %.17g\n", 1 + (0 ? 10 : 20)
printf "V06 l1-long generated %.17g\n", 0.1000000000000000055511151231257827021181583404541015625
printf "V06 l1-long handwritten %.17g\n", 0.1
printf "V06 l2-hex-binary generated %.17g\n", 0x1F + 101b
printf "V06 l2-hex-binary handwritten %.17g\n", 31+5
printf "V06 l3-forms generated %.17g\n", 2.5e-3 + .5 + 7.
printf "V06 l3-forms handwritten %.17g\n", 0.0025+0.5+7
printf "V06 l4-d-exponent generated %.17g\n", 1.5D+2
printf "V06 l4-d-exponent handwritten %.17g\n", 1.5d+2
printf "V06 l5-big-integer generated %.17g\n", 123456789012345678901234567890
printf "V06 l5-big-integer handwritten %.17g\n", 1.2345678901234568e29
printf "V06 l6-pi-digits generated %.17g\n", 3.14159265358979323846264338327950288
printf "V06 l6-pi-digits handwritten %.17g\n", pi
printf "V06 m-abs generated %.17g\n", abs(0.5)
printf "V06 m-abs handwritten %.17g\n", ABS( 0.5 )
printf "V06 m-sqr generated %.17g\n", sqr(0.5)
printf "V06 m-sqr handwritten %.17g\n", SQR( 0.5 )
printf "V06 m-sqrt generated %.17g\n", sqrt(0.5)
printf "V06 m-sqrt handwritten %.17g\n", SQRT( 0.5 )
printf "V06 m-sin generated %.17g\n", sin(0.5)
printf "V06 m-sin handwritten %.17g\n", SIN( 0.5 )
printf "V06 m-cos generated %.17g\n", cos(0.5)
printf "V06 m-cos handwritten %.17g\n", COS( 0.5 )
printf "V06 m-tan generated %.17g\n", tan(0.5)
printf "V06 m-tan handwritten %.17g\n", TAN( 0.5 )
printf "V06 m-asin generated %.17g\n", asin(0.5)
printf "V06 m-asin handwritten %.17g\n", ASIN( 0.5 )
printf "V06 m-acos generated %.17g\n", acos(0.5)
printf "V06 m-acos handwritten %.17g\n", ACOS( 0.5 )
printf "V06 m-atan generated %.17g\n", atan(0.5)
printf "V06 m-atan handwritten %.17g\n", ATAN( 0.5 )
printf "V06 m-sinh generated %.17g\n", sinh(0.5)
printf "V06 m-sinh handwritten %.17g\n", SINH( 0.5 )
printf "V06 m-cosh generated %.17g\n", cosh(0.5)
printf "V06 m-cosh handwritten %.17g\n", COSH( 0.5 )
printf "V06 m-tanh generated %.17g\n", tanh(0.5)
printf "V06 m-tanh handwritten %.17g\n", TANH( 0.5 )
printf "V06 m-asinh generated %.17g\n", asinh(0.5)
printf "V06 m-asinh handwritten %.17g\n", ASINH( 0.5 )
printf "V06 m-acosh generated %.17g\n", acosh(1.5)
printf "V06 m-acosh handwritten %.17g\n", ACOSH( 1.5 )
printf "V06 m-atanh generated %.17g\n", atanh(0.5)
printf "V06 m-atanh handwritten %.17g\n", ATANH( 0.5 )
printf "V06 m-log generated %.17g\n", log(0.5)
printf "V06 m-log handwritten %.17g\n", LOG( 0.5 )
printf "V06 m-exp generated %.17g\n", exp(0.5)
printf "V06 m-exp handwritten %.17g\n", EXP( 0.5 )
printf "V06 m-ceil generated %.17g\n", ceil(0.5)
printf "V06 m-ceil handwritten %.17g\n", CEIL( 0.5 )
printf "V06 m-floor generated %.17g\n", floor(0.5)
printf "V06 m-floor handwritten %.17g\n", FLOOR( 0.5 )
printf "V06 m-ellipticK generated %.17g\n", ellipticK(0.5)
printf "V06 m-ellipticK handwritten %.17g\n", ELLIPTICK( 0.5 )
printf "V06 m-ellipticE generated %.17g\n", ellipticE(0.5)
printf "V06 m-ellipticE handwritten %.17g\n", ELLIPTICE( 0.5 )
printf "V06 m-wrap_inverse generated %.17g\n", wrap_inverse(0.5)
printf "V06 m-wrap_inverse handwritten %.17g\n", WRAP_INVERSE( 0.5 )
printf "V06 m-atan2 generated %.17g\n", atan2(0.5, 0.25)
printf "V06 m-atan2 handwritten %.17g\n", ATAN2(0.5,0.25)
printf "V06 m-pow generated %.17g\n", pow(0.5, 0.25)
printf "V06 m-pow handwritten %.17g\n", POW(0.5,0.25)
printf "V06 m-minimum generated %.17g\n", minimum(0.5, 0.25)
printf "V06 m-minimum handwritten %.17g\n", MINIMUM(0.5,0.25)
printf "V06 m-maximum generated %.17g\n", maximum(0.5, 0.25)
printf "V06 m-maximum handwritten %.17g\n", MAXIMUM(0.5,0.25)
printf "V06 m-incompleteEllipticF generated %.17g\n", incompleteEllipticF(0.5, 0.25)
printf "V06 m-incompleteEllipticF handwritten %.17g\n", INCOMPLETEELLIPTICF(0.5,0.25)
printf "V06 m-incompleteEllipticE generated %.17g\n", incompleteEllipticE(0.5, 0.25)
printf "V06 m-incompleteEllipticE handwritten %.17g\n", INCOMPLETEELLIPTICE(0.5,0.25)
printf "V06 m-wrap_compose generated %.17g\n", wrap_compose(0.5, 0.25)
printf "V06 m-wrap_compose handwritten %.17g\n", WRAP_COMPOSE(0.5,0.25)
printf "V06 v1-internal generated %.17g\n", vertex_count + edge_count + pi * e
printf "V06 v1-internal handwritten %.17g\n", vertex_count+edge_count+PI*E
printf "V06 target body1 %.17g\n", body[1].target
printf "V06 parameter side %.17g\n", side
q
q
