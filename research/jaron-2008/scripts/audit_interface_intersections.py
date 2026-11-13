"""Advisory geometry audit of engine-exported disconnected interface sheets.

Reports transverse edge/triangle crossings between distinct components. It
does not certify the absence of coplanar intersections or replace the engine.
"""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np


def audit(path):
    vertices, facets = {}, []
    for line in path.read_text().splitlines():
        fields = line.split()
        if fields and fields[0] == 'v': vertices[int(fields[1])] = list(map(float, fields[2:5]))
        if fields and fields[0] == 'f': facets.append(tuple(map(int, fields[1:4])))
    parents = {v: v for v in vertices}
    def find(v):
        while parents[v] != v:
            parents[v] = parents[parents[v]]; v = parents[v]
        return v
    for face in facets:
        for v in face[1:]: parents[find(v)] = find(face[0])
    components = np.array([find(f[0]) for f in facets])
    triangles = np.array([[vertices[v] for v in f] for f in facets])
    lo, hi = triangles.min(axis=1), triangles.max(axis=1)
    pairs, hits = 0, []
    for start in range(0, len(facets), 128):
        end = min(start+128, len(facets))
        overlap = np.all(lo[start:end, None] <= hi[None]+1e-12, axis=2) & np.all(hi[start:end, None]+1e-12 >= lo[None], axis=2)
        overlap &= components[start:end, None] != components[None]
        left, right = np.where(overlap)
        left += start; keep = left < right; left, right = left[keep], right[keep]
        pairs += len(left)
        if not len(left): continue
        crossed = np.zeros(len(left), dtype=bool)
        for reverse in [False, True]:
            a, b = triangles[right if reverse else left], triangles[left if reverse else right]
            e1, e2 = b[:, 1]-b[:, 0], b[:, 2]-b[:, 0]
            for edge in range(3):
                origin = a[:, edge]; direction = a[:, (edge+1)%3]-origin
                h = np.cross(direction, e2); determinant = np.einsum('ij,ij->i', e1, h)
                inverse = np.divide(1., determinant, out=np.zeros_like(determinant), where=abs(determinant)>1e-14)
                offset = origin-b[:, 0]; u = np.einsum('ij,ij->i', offset, h)*inverse
                q = np.cross(offset, e1); v = np.einsum('ij,ij->i', direction, q)*inverse
                distance = np.einsum('ij,ij->i', e2, q)*inverse
                crossed |= (abs(determinant)>1e-14) & (u>1e-10) & (v>1e-10) & (u+v<1-1e-10) & (distance>1e-10) & (distance<1-1e-10)
        hits += [(int(a), int(b)) for a, b in zip(left[crossed], right[crossed])]
    return dict(advisory=True, source=str(path), source_sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
                vertices=len(vertices), facets=len(facets), components=len(set(components.tolist())),
                candidate_pairs=pairs, crossing_pairs=len(hits),
                examples=[dict(facet_rows=[a+1, b+1], vertex_ids=[facets[a], facets[b]]) for a, b in hits[:10]],
                method='Strict interior segment/triangle intersections, between disconnected sheets; no coordinate fitting.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('interface', type=Path); parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args(); result = audit(args.interface)
    args.output.write_text(json.dumps(result, indent=2)+'\n')
    print(json.dumps({k:result[k] for k in ['components','candidate_pairs','crossing_pairs']}))
