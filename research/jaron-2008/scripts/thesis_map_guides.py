"""Complete wetting map strokes in Figs. 5.18/5.19 using labelled vector paths.

Original partial trace artifacts are archived before regeneration. ED/FE are
split at the source curve's maximum volume (E), rather than a typed angle.
All map traces use theta as the independent coordinate, clipped to <=90 deg.
"""
import hashlib
import json
import math
from pathlib import Path
import shutil
import pymupdf

project=Path(__file__).resolve().parents[1];manifest=json.loads((project/'research.json').read_text(encoding='utf-8'))
reference=next(s for s in manifest['sources'] if s['role']=='thesis');source=project/reference['file']
assert hashlib.sha256(source.read_bytes()).hexdigest()==reference['sha256']
path=project/'data/inputs/fig-traces.json';text=path.read_text(encoding='utf-8');cfg=json.loads(text);doc=pymupdf.open(source)
changes=[]
specs=[('thesis-fig5.18','left-solid',list(range(74,135)),'full'),('thesis-fig5.18','GH',[203],'full'),
       ('thesis-fig5.18','HI',[204],'full'),('thesis-fig5.18','BC',[197],'full'),
       ('thesis-fig5.18','ED',list(range(205,221)),'upper'),('thesis-fig5.18','FE',list(range(205,221)),'lower'),
       ('thesis-fig5.19','BC',[223],'full'),('thesis-fig5.19','HG',[220],'full'),
       ('thesis-fig5.19','JL',[219],'full'),('thesis-fig5.19','KL',[222],'full'),
       ('thesis-fig5.19','FE',[224],'lower'),('thesis-fig5.19','ED',[224],'upper')]
for crop_name,label,indices,part in specs:
    crop=cfg['crops'][crop_name];cal=next(t['calibration'] for t in cfg['traces'] if t['crop']==crop_name)
    scale=crop['dpi']/72;origin=[math.floor(crop['bbox'][i]*scale) for i in [0,1]];paths=doc[crop['page']-1].get_drawings();guide={}
    for index in indices:
        curve=paths[index];assert all(item[0]=='l' for item in curve['items'])
        points=[curve['items'][0][1]]+[item[2] for item in curve['items']]
        for p in points:
            xy=[]
            for k,axis in enumerate(['x','y']):
                c=cal[axis];pixel=(p.x if k==0 else p.y)*scale-origin[k]+1
                xy.append(c['values'][0]+(pixel-c['pixels'][0])/(c['pixels'][1]-c['pixels'][0])*(c['values'][1]-c['values'][0]))
            guide[xy[1]]=xy[0]
    guide=sorted(guide.items());peak=max(guide,key=lambda p:p[1])[0]
    if part=='lower':guide=[p for p in guide if p[0]<=peak]
    if part=='upper':guide=[p for p in guide if p[0]>=peak]
    name=crop_name+'-'+label
    changes.append(dict(name=name,crop=crop_name,calibration=cal,transpose=True,
        halfwidth=2.5*abs((cal['x']['values'][1]-cal['x']['values'][0])/(cal['x']['pixels'][1]-cal['x']['pixels'][0])),
        range=[max(2,guide[0][0]),min(90,guide[-1][0])],color=[0,0,0],tolerance=110,guide=guide,vector_paths=indices,
        method='Labelled PDF vector stroke guides pixel digitization; ED/FE split at E maximum volume. Existing partial traces superseded; wetting half only.'))
backup=project.parents[1]/'build-mcp-gui/cc47-approved-overlays';backup.mkdir(exist_ok=True)
for crop in ['thesis-fig5.18','thesis-fig5.19']:
    target=backup/(crop+'-original.png');assert not target.exists();shutil.copyfile(project/'figures'/crop/'page-overlay.png',target)
archive={}
for t in changes:
    folder=project/'figures'/t['name']
    if folder.is_dir():
        destination=backup/t['name'];destination.mkdir(exist_ok=False)
        for artifact in ['trace.csv','trace.csv.json','calibration.json','overlay.png']:
            if (folder/artifact).exists():
                shutil.copyfile(folder/artifact,destination/artifact)
                archive[t['name']+'/'+artifact]=hashlib.sha256((folder/artifact).read_bytes()).hexdigest()
(backup/'map-original-trace-hashes.json').write_text(json.dumps(archive,indent=2)+'\n')
start=text.index('[',text.index('"traces"'));_,end=json.JSONDecoder().raw_decode(text,start)
updated={t['name']:t for t in changes};traces=[updated.pop(t['name'],t) for t in cfg['traces']];traces+=list(updated.values())
# Preserve the other top-level records and all original trace objects; replace
# only the array, with compact records suitable for machine-generated guides.
text=text[:start]+'[\n  '+',\n  '.join(json.dumps(t,ensure_ascii=False) for t in traces)+'\n ]'+text[end:]
assert len(json.loads(text)['traces'])==len(cfg['traces'])+len(updated)
path.write_text(text,encoding='utf-8');print('Prepared',len(changes),'complete map traces, including',len(updated),'new boundary lines.')
