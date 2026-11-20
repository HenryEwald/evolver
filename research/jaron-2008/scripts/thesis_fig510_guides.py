"""Select wetting plug lines from thesis Fig. 5.10 for MATLAB digitization.

Coincident strokes are deduplicated. The nine negative-slope groups include
0 degrees; their slope ratios to that limiting line are cos(0:10:80).
The 90-degree horizontal line is identified in the caption. Only 10-80 are
traced. This labels the plotted data; it does not supply numerical results.
"""
import hashlib
import json
import math
from pathlib import Path

import pymupdf

project = Path(__file__).resolve().parents[1]
manifest = json.loads((project / 'research.json').read_text(encoding='utf-8'))
reference = next(s for s in manifest['sources'] if s['role'] == 'thesis')
source = project / reference['file']
assert hashlib.sha256(source.read_bytes()).hexdigest() == reference['sha256']
path = project / 'data/inputs/fig-traces.json'
text = path.read_text(encoding='utf-8'); inputs = json.loads(text)
crop = inputs['crops']['thesis-fig5.10']; scale = crop['dpi'] / 72
origin = [math.floor(crop['bbox'][i] * scale) for i in [0, 1]]
document = pymupdf.open(source); paths = document[crop['page'] - 1].get_drawings()
panels = [('1.1', 0, 6, -6, 16), ('1.5', 153, 6, -6, 16),
          ('3', 340, 10, -10, 25), ('5', 495, 15, -15, 35)]
extra = []
for ar, axis, xmax, ymin, ymax in panels:
    frame = paths[axis]['rect']; groups = []
    for index, curve in enumerate(paths):
        bounds = curve['rect']
        if not (curve['width'] and curve['width'] > 1 and len(curve['items']) > 20 and
                bounds.x0 >= frame.x0-.2 and bounds.x1 <= frame.x1+.2 and
                bounds.y0 >= frame.y0-.2 and bounds.y1 <= frame.y1+.2 and
                all(item[0] == 'l' for item in curve['items'])):
            continue
        points = [curve['items'][0][1]] + [item[2] for item in curve['items']]
        xm = sum(p.x for p in points)/len(points); ym = sum(p.y for p in points)/len(points)
        denominator = sum((p.x-xm)**2 for p in points)
        if not denominator: continue
        slope = sum((p.x-xm)*(p.y-ym) for p in points)/denominator
        if slope <= .01: continue
        intercept = ym-slope*(xm-frame.x0)
        same = next((g for g in groups if abs(g['slope']-slope)<.002 and abs(g['intercept']-intercept)<.2), None)
        if same is None:
            groups.append(dict(slope=slope, intercept=intercept, path=index, points=points))
        elif len(points)>len(same['points']):
            same.update(path=index, points=points)
    groups.sort(key=lambda g: -g['slope'])
    assert len(groups) in [8, 9], (ar, [(g['path'], g['slope']) for g in groups])
    pixel = lambda value, component: value*scale-origin[component]+1
    cal = {'x': {'pixels': [pixel(frame.x0, 0), pixel(frame.x1, 0)], 'values': [0, xmax], 'unit': 'V*'},
           'y': {'pixels': [pixel(frame.y1, 1), pixel(frame.y0, 1)], 'values': [ymin, ymax], 'unit': 'E*'}}
    wetting = groups[1:] if len(groups)==9 else groups
    limiting_slope = groups[0]['slope'] if len(groups)==9 else groups[0]['slope']/math.cos(math.radians(10))
    for rank, curve in enumerate(wetting, 1):
        theta = rank*10
        assert abs(curve['slope']/limiting_slope-math.cos(math.radians(theta))) < .0003
        guide = {}
        for point in curve['points']:
            guide[(point.x-frame.x0)*xmax/frame.width] = ymax-(point.y-frame.y0)*(ymax-ymin)/frame.height
        guide = sorted(guide.items()); name = f'thesis-fig5.10-AR{ar}-theta{theta}'
        assert not any(t['name'] == name for t in inputs['traces'])
        extra.append(dict(name=name, crop='thesis-fig5.10', calibration=cal, transpose=False,
                          halfwidth=2.3*(ymax-ymin)/(frame.height*scale), range=[guide[0][0], guide[-1][0]],
                          color=[0, 0, 0], tolerance=110, guide=guide, vector_path=curve['path'],
                          method='Deduplicated PDF vector path guides pixel mask; digitize_curve supplies data. Angle inferred from ordering and verified by slope ratios to the limiting line.'))
start = text.index('[', text.index('"traces"')); _, end = json.JSONDecoder().raw_decode(text, start)
text = text[:end-1] + ',\n' + ',\n'.join(json.dumps(t) for t in extra) + '\n' + text[end-1:]
assert len(json.loads(text)['traces']) == len(inputs['traces'])+len(extra)
path.write_text(text, encoding='utf-8')
print(f'Added {len(extra)} wetting plug curve guides from Fig. 5.10.')
