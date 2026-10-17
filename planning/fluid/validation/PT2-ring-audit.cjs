// Independent audit of linear, single-body Phase A Evolver dumps.
// Usage: node planning/fluid/validation/PT2-ring-audit.cjs snapshot.dmp [...]
// Fixed tank outline is excluded. Not a general self-intersection test.
// V25: the expected Euler characteristic comes from the dumped seed_chi
// (0 when absent, the ring); branch checks report wall contacts and
// collapsed window crossings.
const fs = require('node:fs');
const tol = 1e-8;
const names = new Set(['xpos','xneg','ypos','yneg','xzero','yzero',
  'xpv','xnv','ypv','ynv','vz']);
const locks = ['xpos','xneg','ypos','yneg'];
const seams = ['xzero','yzero','xpv','xnv','ypv','ynv','vz'];
const sub = (a,b)=>a.map((x,i)=>x-b[i]);
const cross = (a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const dot = (a,b)=>a.reduce((s,x,i)=>s+x*b[i],0);
const equal = (a,b)=>a.size===b.size && [...a].every(x=>b.has(x));
function implies(tags,n) {
  if(tags.has(n)) return true;
  if(n==='xpos') return tags.has('xzero') || tags.has('xpv');
  if(n==='xneg') return tags.has('xzero') || tags.has('xnv');
  if(n==='ypos') return tags.has('yzero') || tags.has('ypv');
  if(n==='yneg') return tags.has('yzero') || tags.has('ynv');
  return false;
}
function audit(file) {
  const text=fs.readFileSync(file,'utf8');
  const p={};
  for(const m of text.matchAll(/^PARAMETER\s+(\w+)\s*=\s*([-+\deE.]+)/gm))
    p[m[1].toUpperCase()]=Number(m[2]);
  // V25 seeds record their Euler characteristic (ring 0, open seeds 2).
  const chi=Number.isFinite(p.SEED_CHI)?p.SEED_CHI:0;
  for(const key of ['RD','HC','BB','VW','UVH'])
    if(!Number.isFinite(p[key])) throw Error(`Missing ${key} in ${file}`);
  const verts=new Map(),edges=new Map(),faces=new Map();
  let section='';
  for(const line of text.split(/\r?\n/)) {
    const hdr=line.match(/^(vertices|edges|faces|bodies|read)\b/i);
    if(hdr) {section=hdr[1].toLowerCase();continue;}
    if(!/^\s*\d+\s/.test(line)) continue;
    const t=line.trim().split(/\s+/),id=Number(t[0]);
    const tags=new Set(t.filter(x=>names.has(x)));
    const fixed=t.includes('fixed');
    if(section==='vertices') verts.set(id,{xyz:t.slice(1,4).map(Number),tags,fixed});
    if(section==='edges') edges.set(id,{v:t.slice(1,3).map(Number),tags,fixed,uses:[]});
    if(section==='faces') {
      const e=[];
      for(let i=1;i<t.length && /^-?\d+$/.test(t[i]);i++) e.push(Number(t[i]));
      faces.set(id,{e,tags});
    }
  }
  if(!faces.size) throw Error(`No facets in ${file}`);
  let loops=0,facetTags=0,sector=0,edgeTags=0,vertexTags=0,bad=0,degenerate=0;
  let volume=0,area=0,minArea=Infinity,maxArea=0;
  const sectors={};
  const usedV=new Set(),usedE=new Set(),adj=new Map();
  const values=([x,y,z])=>({
    xpos:x,xneg:-x,ypos:y,yneg:-y,xzero:x,yzero:y,
    xpv:(x-p.VW)*(p.RD-x),xnv:(-p.VW-x)*(p.RD+x),
    ypv:(y-p.VW)*(p.RD-y),ynv:(-p.VW-y)*(p.RD+y),
    vz:(p.HC+p.UVH-z)*(z+p.HC),
    tank:1-(x*x+y*y)/(p.RD*p.RD)-Math.pow(Math.max(0,Math.abs(z)-p.HC)/p.BB,2)});
  for(const [id,f] of faces) {
    if(f.e.length!==3) throw Error(`Nontriangle facet ${id}`);
    const oriented=f.e.map(eid=>{
      const e=edges.get(Math.abs(eid));
      if(!e) throw Error(`Missing edge ${eid}`);
      e.uses.push({sign:Math.sign(eid),face:id}); usedE.add(Math.abs(eid));
      return eid>0?e.v:[e.v[1],e.v[0]];
    });
    if(oriented.some((e,i)=>e[1]!==oriented[(i+1)%3][0])) loops++;
    const v=oriented.map(e=>e[0]);
    v.forEach(id=>usedV.add(id));
    const pts=v.map(id=>verts.get(id).xyz);
    const ar=Math.hypot(...cross(sub(pts[1],pts[0]),sub(pts[2],pts[0])))/2;
    minArea=Math.min(minArea,ar);maxArea=Math.max(maxArea,ar);area+=ar;
    if(ar<=1e-12) degenerate++;
    const dv=dot(pts[0],cross(pts[1],pts[2]))/6;
    volume+=dv;
    const fl=locks.filter(n=>f.tags.has(n));
    const key=fl.join('+');
    if(!sectors[key]) sectors[key]={facets:0,area:0,volume:0,minArea:Infinity};
    sectors[key].facets++; sectors[key].area+=ar; sectors[key].volume+=dv;
    sectors[key].minArea=Math.min(sectors[key].minArea,ar);
    if(fl.length!==2 || !(f.tags.has('xpos')!==f.tags.has('xneg')) ||
        !(f.tags.has('ypos')!==f.tags.has('yneg'))) facetTags++;
    if(pts.some(pt=>fl.some(n=>values(pt)[n]<-tol))) sector++;
    for(const vi of v) {
      if(!adj.has(vi)) adj.set(vi,new Set());
      v.filter(x=>x!==vi).forEach(x=>adj.get(vi).add(x));
    }
  }
  let edgeUse=0,crossings=0,minLength=Infinity,maxLength=0;
  for(const id of usedE) {
    const e=edges.get(id),a=verts.get(e.v[0]).xyz,b=verts.get(e.v[1]).xyz;
    const len=Math.hypot(...sub(a,b));minLength=Math.min(minLength,len);maxLength=Math.max(maxLength,len);
    if(e.uses.length!==2 || e.uses.reduce((s,u)=>s+u.sign,0)!==0) edgeUse++;
    const isSeam=seams.some(n=>e.tags.has(n));
    if(isSeam) {
      const planes=['xzero','yzero'].filter(n=>e.tags.has(n));
      const radial=['xpv','xnv','ypv','ynv'].filter(n=>e.tags.has(n));
      if(planes.length!==1 || radial.length!==1 || !e.tags.has('vz') ||
          e.tags.size!==3 || ((radial[0]==='xpv'||radial[0]==='xnv')!==e.tags.has('yzero')))
        edgeTags++;
    } else if(e.uses.some(u=>!equal(e.tags,faces.get(u.face).tags))) edgeTags++;
    if(e.v.some(id=>[...e.tags].some(n=>!implies(verts.get(id).tags,n)))) vertexTags++;
    // A strict transverse crossing of a vane plane outside the window.
    for(const axis of [0,1]) {
      if(a[axis]*b[axis]>=0 || Math.abs(a[axis]-b[axis])<tol) continue;
      const t=-a[axis]/(b[axis]-a[axis]);
      const q=a.map((x,i)=>x+t*(b[i]-x));
      const r=Math.abs(q[1-axis]);
      if(Math.min(Math.abs(a[axis]),Math.abs(b[axis]))>tol &&
         (r<p.VW-tol || q[2]<-p.HC-tol || q[2]>p.HC+p.UVH+tol)) crossings++;
    }
  }
  for(const id of usedV) {
    const v=verts.get(id),vals=values(v.xyz);
    if(vals.tank<-tol || [...v.tags].some(n=>n==='xzero'||n==='yzero'?
      Math.abs(vals[n])>tol:vals[n]<-tol)) bad++;
    const seam=seams.some(n=>v.tags.has(n));
    if(!seam && locks.filter(n=>v.tags.has(n)).length!==2) vertexTags++;
  }
  const seen=new Set(),stack=[[...usedV][0]];
  while(stack.length) {
    const v=stack.pop();if(seen.has(v)) continue;seen.add(v);
    for(const n of adj.get(v)) if(!seen.has(n)) stack.push(n);
  }
  // Each vertex link must be one cycle, detecting pinches missed by Euler alone.
  let vertexLinks=0;
  const links=new Map([...usedV].map(id=>[id,new Map()]));
  for(const f of faces.values()) {
    const v=f.e.map(eid=>{const e=edges.get(Math.abs(eid));return eid>0?e.v[0]:e.v[1];});
    for(let i=0;i<3;i++) {
      const link=links.get(v[i]),a=v[(i+1)%3],b=v[(i+2)%3];
      for(const [x,y] of [[a,b],[b,a]]) {if(!link.has(x)) link.set(x,[]);link.get(x).push(y);}
    }
  }
  for(const link of links.values()) {
    const done=new Set(),todo=[[...link.keys()][0]];
    while(todo.length) {const x=todo.pop();if(done.has(x)) continue;done.add(x);todo.push(...link.get(x).filter(n=>!done.has(n)));}
    if(done.size!==link.size || [...link.values()].some(n=>n.length!==2)) vertexLinks++;
  }
  // V25 branch checks. Wall: a non-seam vertex on a lock plane inside a vane
  // window (an artificial wall). Width: per crossed window, the smaller of the
  // radial and axial extents of its seam vertices; below 0.01 RD it collapsed.
  let wall=0;const extent={};
  for(const id of usedV) {
    const v=verts.get(id),[x,y,z]=v.xyz,inWin=z>=-p.HC && z<=p.HC+p.UVH;
    const seam=v.tags.has('xzero')||v.tags.has('yzero');
    if(!seam && inWin && ((Math.abs(x)<=tol && Math.abs(y)>=p.VW) ||
        (Math.abs(y)<=tol && Math.abs(x)>=p.VW))) wall++;
    for(const n of ['xpv','xnv','ypv','ynv']) if(v.tags.has(n)) {
      const r=n[0]==='x'?x:y,e=extent[n]||(extent[n]={rmin:Infinity,rmax:-Infinity,zmin:Infinity,zmax:-Infinity});
      e.rmin=Math.min(e.rmin,r);e.rmax=Math.max(e.rmax,r);e.zmin=Math.min(e.zmin,z);e.zmax=Math.max(e.zmax,z);
    }
  }
  const widths=Object.fromEntries(Object.entries(extent).map(([n,e])=>[n,Math.min(e.rmax-e.rmin,e.zmax-e.zmin)]));
  const collapsed=Object.values(widths).filter(w=>w<0.01*p.RD).length;
  const isolatedVertices=[...verts].filter(([id,v])=>!v.fixed && !usedV.has(id)).length;
  const unusedEdges=[...edges].filter(([id,e])=>!e.fixed && !usedE.has(id)).length;
  const result={file,vertices:usedV.size,edges:usedE.size,facets:faces.size,
    euler:usedV.size-usedE.size+faces.size,connected:seen.size===usedV.size,
    edgeUse,loops,vertexLinks,facetTags,sector,edgeTags,vertexTags,bad,crossings,
    isolatedVertices,unusedEdges,degenerate,volume,area,
    edgeRatio:minLength>0?maxLength/minLength:1e300,
    areaRatio:minArea>0?maxArea/minArea:1e300,sectors,expectedEuler:chi,wall,widths,collapsed};
  result.topologyPass=result.euler===chi && result.connected && volume>0 &&
    [edgeUse,loops,vertexLinks,facetTags,sector,edgeTags,vertexTags,bad,crossings,
      isolatedVertices,unusedEdges].every(n=>n===0);
  result.qualityPass=degenerate===0 && result.edgeRatio<=10 && result.areaRatio<=100;
  result.branchPass=wall===0 && collapsed===0;
  return result;
}
const results=process.argv.slice(2).map(audit);
if(!results.length) throw Error('Supply at least one .dmp file');
console.log(JSON.stringify(results,null,2));
if(results.some(r=>!r.topologyPass || !r.qualityPass || !r.branchPass)) process.exitCode=1;
