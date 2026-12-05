procedure sheet ( integer it ) {
  printf "SHEET it %d E %.10g sheetA %.8g sheetN %d sheetMin %.3e freeA %.8g freeN %d freeMin %.3e wallV %d scale %.3e\n", it, total_energy,
    sum(facet ff where sum(ff.vertex,hit_constraint 1)==3, area), sum(facet ff where sum(ff.vertex,hit_constraint 1)==3, 1),
    min(facet ff where sum(ff.vertex,hit_constraint 1)==3, area),
    sum(facet ff where sum(ff.vertex,hit_constraint 1)<3, area), sum(facet ff where sum(ff.vertex,hit_constraint 1)<3, 1),
    min(facet ff where sum(ff.vertex,hit_constraint 1)<3, area), sum(vertex,hit_constraint 1), scale;
}
itn := 0; sheet(0);
for ( itn := 10 ; itn <= 200 ; itn += 10 ) { g 10; if itn imod 20 == 0 then { u; }; if itn imod 50 == 0 then { sheet(itn); }; };
q
q
