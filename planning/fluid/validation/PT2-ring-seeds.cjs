// Window-crossing seed variants of the zero-thickness vane tank (Phase A V25).
// Usage: node planning/fluid/validation/PT2-ring-seeds.cjs outdir [model]
// Reads fe/vanetank-zero-thickness.fe (the ring, W4) and writes one datafile
// per seed. A seed keeps a chain of quadrants and crosses only the listed vane
// windows. At a window that is not crossed, the seam loop becomes a flat cap
// carrying the adjacent sector's locks; when both sides are kept, the loop is
// duplicated so that each side gets its own cap. Caps reuse the edge signs
// of the face they replace, so every seed stays consistently outward.
const fs = require('node:fs');
const path = require('node:path');

const [outdir, model = 'fe/vanetank-zero-thickness.fe'] = process.argv.slice(2);
if (!outdir) throw Error('Supply an output directory');

const QUAD = {
  Q1: {locks: 'xpos ypos', faces: [1, 5, 9, 13]},
  Q2: {locks: 'xneg ypos', faces: [2, 6, 10, 14]},
  Q3: {locks: 'xneg yneg', faces: [3, 7, 11, 15]},
  Q4: {locks: 'xpos yneg', faces: [4, 8, 12, 16]},
};
// Seam loop of each window: vertices, edges and the two adjacent quadrants.
const WINDOW = {
  px: {verts: [11, 15, 19, 23], edges: [29, 41, 45, 49], quads: ['Q4', 'Q1']},
  py: {verts: [12, 16, 20, 24], edges: [30, 42, 46, 50], quads: ['Q1', 'Q2']},
  nx: {verts: [13, 17, 21, 25], edges: [31, 43, 47, 51], quads: ['Q2', 'Q3']},
  ny: {verts: [14, 18, 22, 26], edges: [32, 44, 48, 52], quads: ['Q3', 'Q4']},
};
// Seeds: kept quadrants and crossed windows. W4 must reproduce the ring.
const SEEDS = {
  W4: {keep: ['Q1', 'Q2', 'Q3', 'Q4'], cross: ['px', 'py', 'nx', 'ny'],
       note: 'ring (genus 1): crosses all four windows'},
  W3: {keep: ['Q1', 'Q2', 'Q3', 'Q4'], cross: ['px', 'py', 'nx'],
       note: 'C shape (genus 0): crosses +x, +y and -x; open at the -y window'},
  W2: {keep: ['Q4', 'Q1', 'Q2'], cross: ['px', 'py'],
       note: 'three quadrants (genus 0): crosses +x and +y'},
  W1: {keep: ['Q1', 'Q2'], cross: ['py'],
       note: 'one window (genus 0): crosses +y only'},
};

const src = fs.readFileSync(model, 'utf8').split(/\r?\n/);
const sections = {vertices: [], edges: [], faces: []};
let section = '', headEnd = -1, bodiesAt = -1;
src.forEach((line, i) => {
  const h = line.match(/^(vertices|edges|faces|bodies|read)\b/);
  if (h) {
    section = h[1];
    if (section === 'vertices') headEnd = i;
    if (section === 'bodies') bodiesAt = i;
    return;
  }
  const m = line.match(/^(\d+)\s+(.*)$/);
  if (m && sections[section]) sections[section].push({id: +m[1], rest: m[2]});
});
const readAt = src.findIndex(l => /^read\b/.test(l));
if (headEnd < 0 || bodiesAt < 0 || readAt < 0) throw Error('Unexpected model layout');

const V = new Map(sections.vertices.map(v => [v.id, v.rest]));
const E = new Map(sections.edges.map(e => [e.id, e.rest]));
const F = new Map(sections.faces.map(f => {
  const t = f.rest.split(/\s+/);
  const k = t.findIndex(x => !/^-?\d+$/.test(x));
  return [f.id, {edges: t.slice(0, k).map(Number), tail: t.slice(k).join(' ')}];
}));
const signIn = (faceIds, eid) => {
  for (const fid of faceIds)
    for (const s of F.get(fid).edges) if (Math.abs(s) === eid) return Math.sign(s);
  throw Error(`Edge ${eid} not in faces ${faceIds}`);
};
const withConstraints = (rest, cons) =>
  rest.replace(/\bconstraints\b.*$/, `constraints ${cons}`);

function build(name, seed) {
  const keep = new Set(seed.keep);
  const faces = new Map();
  for (const q of keep) for (const fid of QUAD[q].faces)
    faces.set(fid, {edges: [...F.get(fid).edges], tail: F.get(fid).tail});
  const verts = new Map(), edges = new Map();
  let nextV = 27, nextE = 53, nextF = 17;
  // Copy every element used by a kept face.
  for (const f of faces.values()) for (const s of f.edges) {
    const eid = Math.abs(s);
    edges.set(eid, E.get(eid));
    for (const vid of E.get(eid).split(/\s+/).slice(0, 2).map(Number))
      verts.set(vid, V.get(vid));
  }
  const caps = [];
  for (const [wname, w] of Object.entries(WINDOW)) {
    const [qa, qb] = w.quads;
    const ka = keep.has(qa), kb = keep.has(qb);
    if (!ka && !kb) continue;
    if (ka && kb && seed.cross.includes(wname)) continue; // ordinary seam
    if (seed.cross.includes(wname)) throw Error(`${name}: crossed window ${wname} lacks a side`);
    if (ka !== kb) {
      // One side kept: its loop becomes a cap carrying that side's locks.
      const side = ka ? qa : qb, gone = ka ? qb : qa;
      const cons = QUAD[side].locks;
      for (const vid of w.verts) verts.set(vid, withConstraints(V.get(vid), cons));
      for (const eid of w.edges) edges.set(eid, withConstraints(E.get(eid), `1 ${cons}`));
      caps.push({side, edges: w.edges.map(eid => signIn(QUAD[gone].faces, eid) * eid)});
      continue;
    }
    // Both kept but not crossed: duplicate the loop for side qb.
    const vmap = new Map(), emap = new Map();
    for (const vid of w.verts) {
      vmap.set(vid, nextV);
      verts.set(nextV++, withConstraints(V.get(vid), QUAD[qb].locks));
      verts.set(vid, withConstraints(V.get(vid), QUAD[qa].locks));
    }
    for (const eid of w.edges) {
      const [a, b, ...more] = E.get(eid).split(/\s+/);
      emap.set(eid, nextE);
      edges.set(nextE++, withConstraints([vmap.get(+a), vmap.get(+b), ...more].join(' '),
        `1 ${QUAD[qb].locks}`));
      edges.set(eid, withConstraints(E.get(eid), `1 ${QUAD[qa].locks}`));
    }
    // Side qb's faces and non-seam edges move to the copied loop.
    for (const fid of QUAD[qb].faces) {
      const f = faces.get(fid);
      f.edges = f.edges.map(s => emap.has(Math.abs(s)) ? Math.sign(s) * emap.get(Math.abs(s)) : s);
      for (const s of f.edges) {
        const eid = Math.abs(s);
        if (emap.has(eid) || [...emap.values()].includes(eid)) continue;
        const t = edges.get(eid).split(/\s+/);
        if (vmap.has(+t[0])) t[0] = vmap.get(+t[0]);
        if (vmap.has(+t[1])) t[1] = vmap.get(+t[1]);
        edges.set(eid, t.join(' '));
      }
    }
    caps.push({side: qa, edges: w.edges.map(eid => signIn(QUAD[qb].faces, eid) * eid)});
    caps.push({side: qb, edges: w.edges.map(eid => signIn(QUAD[qa].faces, eid) * emap.get(eid))});
  }
  // Order each cap's edges into a closed loop with consistent signs.
  const ends = s => {
    const t = edges.get(Math.abs(s)).split(/\s+/).map(Number);
    return s > 0 ? [t[0], t[1]] : [t[1], t[0]];
  };
  for (const cap of caps) {
    const loop = [cap.edges[0]], rest = cap.edges.slice(1);
    while (rest.length) {
      const tail = ends(loop[loop.length - 1])[1];
      const k = rest.findIndex(s => ends(s)[0] === tail);
      if (k < 0) throw Error(`${name}: open cap loop`);
      loop.push(rest.splice(k, 1)[0]);
    }
    if (ends(loop[loop.length - 1])[1] !== ends(loop[0])[0]) throw Error(`${name}: cap not closed`);
    faces.set(nextF++, {edges: loop, tail: `constraints 1 ${QUAD[cap.side].locks} // cap`});
  }
  const fraction = keep.size / 4;
  const out = [
    `// ${path.basename(model, '.fe')} seed ${name}: ${seed.note}.`,
    `// Generated by planning/fluid/validation/PT2-ring-seeds.cjs; do not edit by hand.`,
    ...src.slice(0, headEnd),
    'vertices',
    ...sections.vertices.filter(v => v.id <= 10).map(v => `${v.id}  ${v.rest}`),
    ...[...verts].filter(([id]) => id > 10).sort((a, b) => a[0] - b[0]).map(([id, r]) => `${id}  ${r}`),
    '',
    'edges',
    ...sections.edges.filter(e => e.id <= 20).map(e => `${e.id} ${e.rest}`),
    ...[...edges].filter(([id]) => id > 20).sort((a, b) => a[0] - b[0]).map(([id, r]) => `${id} ${r}`),
    '',
    'faces',
    ...[...faces].sort((a, b) => a[0] - b[0]).map(([id, f]) => `${id} ${f.edges.join(' ')} ${f.tail}`),
    '',
    'bodies',
    `1 ${[...faces.keys()].sort((a, b) => a - b).join(" ")} volume ${fraction === 1 ? "" : fraction + "*"}(1-FILL)*VTANK`,
    '',
    ...src.slice(readAt).map(line => line
      .replace(/^seed_name := .*$/, `seed_name := "${name}";`)
      .replace(/^seed_fraction := .*$/, `seed_fraction := ${fraction};`)
      .replace(/^seed_chi := .*$/, `seed_chi := ${name === 'W4' ? 0 : 2};`)),
  ];
  return out.join('\n');
}

fs.mkdirSync(outdir, {recursive: true});
for (const [name, seed] of Object.entries(SEEDS)) {
  const file = path.join(outdir, `seed-${name}.fe`);
  fs.writeFileSync(file, build(name, seed));
  process.stdout.write(`${file}\n`);
}
