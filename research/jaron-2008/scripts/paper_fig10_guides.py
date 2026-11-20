"""Complete wetting Fig. 10 strokes using the labelled solid 30/60/90 lines."""
import hashlib
import json
import math
from pathlib import Path
import shutil

import pymupdf

project=Path(__file__).resolve().parents[1]
manifest=json.loads((project/'research.json').read_text(encoding='utf-8'));source=project/manifest['source']['file']
assert hashlib.sha256(source.read_bytes()).hexdigest()==manifest['source']['sha256']
path=project/'data/inputs/fig-traces.json';text=path.read_text(encoding='utf-8');cfg=json.loads(text)
crop=cfg['crops']['paper-fig10'];scale=crop['dpi']/72;origin=[math.floor(crop['bbox'][i]*scale) for i in [0,1]]
doc=pymupdf.open(source);paths=doc[crop['page']-1].get_drawings();extra=[]
for ar,first in [('3',114),('5',166)]:
    reference=next(t for t in cfg['traces'] if t['name']=='paper-fig10-AR'+ar+'-theta30');cal=reference['calibration']
    assert paths[first+2]['dashes']=='[] 0' and paths[first+5]['dashes']=='[] 0' and paths[first+8]['dashes']=='[] 0'
    for theta in [10,20,40,50,70,80]:
        index=first+theta//10-1;curve=paths[index];assert all(item[0]=='l' for item in curve['items'])
        points=[curve['items'][0][1]]+[item[2] for item in curve['items']];guide={}
        for p in points:
            xy=[]
            for k,axis in enumerate(['x','y']):
                c=cal[axis];pixel=(p.x if k==0 else p.y)*scale-origin[k]+1
                xy.append(c['values'][0]+(pixel-c['pixels'][0])/(c['pixels'][1]-c['pixels'][0])*(c['values'][1]-c['values'][0]))
            guide[xy[0]]=xy[1]
        guide=sorted(guide.items());name='paper-fig10-AR'+ar+'-theta'+str(theta)
        assert not any(t['name']==name for t in cfg['traces'])
        extra.append(dict(name=name,crop='paper-fig10',calibration=cal,transpose=False,
            halfwidth=2.3*abs((cal['y']['values'][1]-cal['y']['values'][0])/(cal['y']['pixels'][1]-cal['y']['pixels'][0])),
            range=[max(guide[0][0],.015),guide[-1][0]],color=[0,0,0],tolerance=110,guide=guide,vector_path=index,
            method='PDF stroke guides the mask; existing tick calibration and digitize_curve supply values. Angles ordered between the labelled solid 30/60/90 curves.'))
start=text.index('[',text.index('"traces"'));_,end=json.JSONDecoder().raw_decode(text,start)
text=text[:end-1]+',\n'+',\n'.join(json.dumps(t) for t in extra)+'\n'+text[end-1:]
assert len(json.loads(text)['traces'])==len(cfg['traces'])+len(extra)
backup=project.parents[1]/'build-mcp-gui/cc47-approved-overlays';backup.mkdir(exist_ok=True)
shutil.copyfile(project/'figures/paper-fig10/page-overlay.png',backup/'paper-fig10-original.png')
path.write_text(text,encoding='utf-8');print('Added',len(extra),'wetting Fig.10 guides; original approved overlay archived.')
