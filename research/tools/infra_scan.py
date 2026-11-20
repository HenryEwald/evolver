import json,csv,os,sys
INFRA=('Model load timed out','Engine exited or failed','busy','Worker closed')
for st in sys.argv[1:]:
    s=json.load(open(st))
    for k,e in s['jobs'].items():
        if k.startswith('replay') or e['status'] not in ('done','quarantined'): continue
        if e['status']=='quarantined': print('Q',k,(e.get('error') or '')[:60]); continue
        d=json.load(open(e['result'])); r=d.get('result',d)
        uri=[a['uri'] for a in r.get('artifacts',[]) if a.get('uri','').endswith('existence.csv')]
        n=0;tot=0
        if uri:
            p=uri[0].replace('file:///','')
            if os.path.exists(p):
                rows=list(csv.DictReader(open(p))); tot=len(rows); n=sum(1 for x in rows if any(t in x.get('error','') for t in INFRA))
        print('I' if n else 'ok',k,r.get('state'),f'{n}/{tot}')
