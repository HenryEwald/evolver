"""Recover the overlapping legend-labelled curves in thesis Figs. 5.8/5.9."""
import hashlib
import json
import math
from pathlib import Path
import shutil
import pymupdf

project=Path(__file__).resolve().parents[1];manifest=json.loads((project/'research.json').read_text(encoding='utf-8'))
reference=next(s for s in manifest['sources'] if s['role']=='thesis');source=project/reference['file']
assert hashlib.sha256(source.read_bytes()).hexdigest()==reference['sha256']
path=project/'data/inputs/fig-traces.json';text=path.read_text(encoding='utf-8');cfg=json.loads(text);doc=pymupdf.open(source);extra=[]
for crop_name,ar,index in [('thesis-fig5.8','1.1',67),('thesis-fig5.8','1.5',68),('thesis-fig5.8','3.0',69),('thesis-fig5.9','1.1',88),('thesis-fig5.9','1.5',89)]:
    crop=cfg['crops'][crop_name];cal=next(t['calibration'] for t in cfg['traces'] if t['crop']==crop_name)
    scale=crop['dpi']/72;origin=[math.floor(crop['bbox'][i]*scale) for i in [0,1]]
    curve=doc[crop['page']-1].get_drawings()[index];assert all(item[0]=='l' for item in curve['items'])
    points=[curve['items'][0][1]]+[item[2] for item in curve['items']];guide={}
    for p in points:
        xy=[]
        for k,axis in enumerate(['x','y']):
            c=cal[axis];pixel=(p.x if k==0 else p.y)*scale-origin[k]+1
            xy.append(c['values'][0]+(pixel-c['pixels'][0])/(c['pixels'][1]-c['pixels'][0])*(c['values'][1]-c['values'][0]))
        guide[xy[0]]=xy[1]
    guide=sorted(guide.items());name=crop_name+'-AR'+ar;assert not any(t['name']==name for t in cfg['traces'])
    extra.append(dict(name=name,crop=crop_name,calibration=cal,transpose=False,
        halfwidth=3*abs((cal['y']['values'][1]-cal['y']['values'][0])/(cal['y']['pixels'][1]-cal['y']['pixels'][0])),
        range=[max(guide[0][0],0),min(90,guide[-1][0])],color=[0,0,0],tolerance=110,guide=guide,vector_path=index,
        method='Legend dash pattern identifies AR; vector path guides the pixel mask. Nearby overlapping strokes are resolved only to the original raster precision.'))
start=text.index('[',text.index('"traces"'));_,end=json.JSONDecoder().raw_decode(text,start)
text=text[:end-1]+',\n'+',\n'.join(json.dumps(t) for t in extra)+'\n'+text[end-1:]
assert len(json.loads(text)['traces'])==len(cfg['traces'])+len(extra)
backup=project.parents[1]/'build-mcp-gui/cc47-approved-overlays';backup.mkdir(exist_ok=True)
for crop in ['thesis-fig5.8','thesis-fig5.9']:shutil.copyfile(project/'figures'/crop/'page-overlay.png',backup/(crop+'-original.png'))
path.write_text(text,encoding='utf-8');print('Added',len(extra),'overlapping wetting summary curves.')
