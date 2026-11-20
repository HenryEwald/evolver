"""Select Fig. 11 wetting curves from PDF vector paths, then digitize in MATLAB.

The caption specifies 10-degree increments and solid 30/60/90-degree curves.
The AR 3 panel's first plotted curve is dotted (20 degrees); no 10-degree
path is present. Path indices refer to the SHA-256-checked source, not fits.
"""
import hashlib
import json
import math
from pathlib import Path

import pymupdf

project = Path(__file__).resolve().parents[1]
manifest = json.loads((project / 'research.json').read_text(encoding='utf-8'))
source = project / manifest['source']['file']
assert hashlib.sha256(source.read_bytes()).hexdigest() == manifest['source']['sha256']
path = project / 'data/inputs/fig-traces.json'
text = path.read_text(encoding='utf-8')
inputs = json.loads(text)
crop = inputs['crops']['paper-fig11']
scale = crop['dpi'] / 72
origin = [math.floor(crop['bbox'][i] * scale) for i in [0, 1]]
document = pymupdf.open(source)
paths = document[crop['page'] - 1].get_drawings()
panels = [('1.1', 3, 14, 10, 4, -5, 15), ('1.5', 35, 47, 10, 8, -10, 15),
          ('3', 69, 82, 20, 20, -30, 30), ('5', 103, 117, 10, 25, -40, 40)]
extra = []
for ar, axis, first, start_angle, xmax, ymin, ymax in panels:
    frame = paths[axis]['rect']
    pixels = lambda value, component: value * scale - origin[component] + 1
    calibration = {'x': {'pixels': [pixels(frame.x0, 0), pixels(frame.x1, 0)],
                         'values': [0, xmax], 'unit': 'V*'},
                   'y': {'pixels': [pixels(frame.y1, 1), pixels(frame.y0, 1)],
                         'values': [ymin, ymax], 'unit': 'E*'}}
    for theta in range(start_angle, 81, 10):
        index = first + (theta - start_angle) // 10
        curve = paths[index]
        assert 1.36 < curve['width'] < 1.37
        assert all(item[0] == 'l' for item in curve['items'])
        if theta % 30 == 0:
            assert curve['dashes'] == '[] 0'
        points = [curve['items'][0][1]] + [item[2] for item in curve['items']]
        guide = {}
        for p in points:
            x = (p.x - frame.x0) * xmax / frame.width
            y = ymax - (p.y - frame.y0) * (ymax - ymin) / frame.height
            guide[x] = y
        guide = sorted(guide.items())
        name = f'paper-fig11-AR{ar}-theta{theta}'
        assert not any(t['name'] == name for t in inputs['traces']), 'Already registered; do not overwrite'
        extra.append(dict(name=name, crop='paper-fig11', calibration=calibration, transpose=False,
                          halfwidth=2.3*(ymax-ymin)/(frame.height*scale),
                          range=[guide[0][0], guide[-1][0]], color=[0, 0, 0], tolerance=110,
                          guide=guide, vector_path=index,
                          method='PDF vector path guides the pixel mask; values still digitized by digitize_curve.m. Caption identifies angles.'))
start = text.index('[', text.index('"traces"'))
_, end = json.JSONDecoder().raw_decode(text, start)
addition = ',\n' + ',\n'.join(json.dumps(t, ensure_ascii=False) for t in extra) + '\n'
text = text[:end-1] + addition + text[end-1:]
assert len(json.loads(text)['traces']) == len(inputs['traces']) + len(extra)
path.write_text(text, encoding='utf-8')
print(f'Added {len(extra)} caption-labelled Fig. 11 curve guides; run fig_traces.m with only these names.')
