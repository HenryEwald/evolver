"""Real interpreter integration checks; stdlib development harness, no mock."""
import json
import math
import os
import re
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time
sys.path.insert(0,str(Path(__file__).resolve().parent))
from client_fixture import Decoder, SESSION, frame, message
import client_fixture
import collections
import geometry_fixture

engine=str(Path(sys.argv[1]).resolve())
root=Path(__file__).resolve().parents[2]
class Peer:
    def __init__(self,model=True,source='fe/cube.fe',sandbox=False,data_only=False,mib=None):
        self.listener=socket.socket(); self.listener.bind(('127.0.0.1',0)); self.listener.listen(1)
        self.listener.settimeout(5)
        args=[engine,'--bridge',str(self.listener.getsockname()[1]),SESSION,'-p1']
        if sandbox: args.append('--sandbox')
        if data_only: args.append('--data-only')
        if model: args.append(str(root/source))
        if len(sys.argv)>2: args=[sys.argv[2],'-batch','-ex','run','-ex','bt','--args']+args
        env=os.environ.copy(); env['EVOLVERPATH']=str(root/'fe')+os.pathsep+str(root/'doc')
        env.pop('EVOLVER_GEOMETRY_MIB',None)
        if mib: env['EVOLVER_GEOMETRY_MIB']=str(mib)
        self.p=subprocess.Popen(args,cwd=root,env=env,stdin=subprocess.DEVNULL,
                                stdout=subprocess.PIPE,stderr=subprocess.PIPE)
        self.output=[bytearray(),bytearray()]; self.threads=[]
        for stream,target in zip((self.p.stdout,self.p.stderr),self.output):
            def drain(stream=stream,target=target):
                for block in iter(lambda:stream.read(4096),b''): target.extend(block)
            t=threading.Thread(target=drain,daemon=True);t.start();self.threads.append(t)
        self.c,_=self.listener.accept(); self.c.settimeout(5);self.d=Decoder();self.events=[]
        self.seq=0;self.request=0;self.generation=0
        self.send('hello',{'role':'client','versions':[1]})
        self.until('command_finished')
    def send(self,kind,payload={},**fields):
        self.seq+=1;self.c.sendall(frame(message(kind,self.seq,payload=payload,**fields)))
    def event(self):
        while not self.events:
            b=self.c.recv(4096)
            assert b,'unexpected control EOF'
            self.events.extend(self.d.feed(b))
        e=self.events.pop(0)
        if 'model_generation' in e:self.generation=int(e['model_generation'])
        return e
    def until(self,kind):
        self.seen=[]
        while True:
            e=self.event()
            self.seen.append(e)
            if e['message_type']==kind:return e
    def snapshot(self):
        """Last complete snapshot published in the events just consumed."""
        found=[e for e in self.seen if e['message_type']=='state_snapshot']
        assert found,'no state_snapshot at this boundary'
        return found[-1]
    def values(self):
        return self.snapshot()['payload']['values']
    def query(self):
        self.request+=1
        self.send('query_state',{},request_id=str(self.request),
                  model_generation=str(self.generation))
        return self.until('state_snapshot')
    def ask(self,elements=None):
        """query_state, optionally asking for one bounded element page
        (phase 12). Returns the snapshot or the recoverable refusal."""
        self.request+=1
        payload={} if elements is None else {'elements':elements}
        self.send('query_state',payload,request_id=str(self.request),
                  model_generation=str(self.generation))
        self.seen=[]
        while True:
            e=self.event(); self.seen.append(e)
            if e['message_type'] in ('state_snapshot','protocol_error'): return e
    def region(self,planes):
        """D-301: query_state with a detail region. Returns the manifest of
        the recaptured surface, or the recoverable refusal."""
        self.request+=1
        self.send('query_state',{'geometry_region':{'planes':planes}},
                  request_id=str(self.request),model_generation=str(self.generation))
        self.seen=[]
        while True:
            e=self.event(); self.seen.append(e)
            if e['message_type']=='protocol_error': return e
            if e['message_type']=='geometry_end': return self.began()[-1]['payload']['manifest']
    def page(self,**elements):
        e=self.ask(elements)
        assert e['message_type']=='state_snapshot',e
        return e['payload']['values']['element_page']
    def submit(self,text):
        self.request+=1; data=text.encode();parts=[]
        # Split only at Unicode boundaries; C input assembly sees exact bytes.
        while data:
            n=min(16384,len(data))
            while n<len(data) and data[n]&0xc0==0x80:n-=1
            parts.append(data[:n].decode());data=data[n:]
        parts=parts or ['']
        for index,part in enumerate(parts):
            self.send('submit_input',dict(input_context='main',text=part,chunk_index=str(index),
                      final=index==len(parts)-1),request_id=str(self.request),model_generation=str(self.generation))
        return self.until('command_finished')
    def geometry(self):
        """Last committed snapshot, decoded. The Decoder only exposes bytes
        after a matching geometry_end, so a partial transaction is invisible."""
        assert self.d.visible is not None,'no committed geometry snapshot'
        return geometry_fixture.Snapshot(self.d.visible)
    def began(self):
        """geometry_begin messages among the events just consumed."""
        return [e for e in self.seen if e['message_type']=='geometry_begin']
    def answer(self,text,reply='q'):
        """Submit text, answering every engine prompt with reply."""
        self.request+=1
        self.send('submit_input',dict(input_context='main',text=text,chunk_index='0',
                  final=True),request_id=str(self.request),
                  model_generation=str(self.generation))
        self.seen=[]
        while True:
            e=self.event(); self.seen.append(e)
            if e['message_type']=='input_needed':
                fields={key:e[key] for key in ('request_id','execution_id',
                        'model_generation','prompt_id')}
                self.send('prompt_reply',
                    dict(input_context=e['payload']['input_context'],text=reply),**fields)
            if e['message_type']=='command_finished': return e
    def display(self,command='autodisplay on'):
        finished=self.submit(command)
        assert finished['payload']['outcome']=='ok',finished
        assert self.began(),'no geometry published for '+command
        return self.geometry()
    def close(self):
        if self.p.poll() is None:self.p.kill()
        self.p.wait(timeout=5);self.c.close();self.listener.close()
        for t in self.threads:t.join(timeout=5)
    def shutdown(self):
        self.send('shutdown');self.until('shutdown_ack')
        assert self.p.wait(timeout=5)==0
        self.close()

p=None
try:
    # D-234: numerical detail is an explicit, bounded, read-only query profile.
    def detail_query(peer,payload,generation=None):
        peer.request+=1
        peer.send('query_state',payload,request_id=str(peer.request),
                  model_generation=str(peer.generation if generation is None else generation))
        while True:
            event=peer.event()
            if event['message_type'] in ('state_snapshot','protocol_error'): return event
    def check_numerical(peer):
        before=peer.snapshot()
        reply=detail_query(peer,{'detail_profile':'numerical'})
        assert reply['message_type']=='state_snapshot',reply
        assert reply['request_id']==str(peer.request)
        assert reply['model_generation']==before['model_generation']
        assert reply['state_revision']==before['state_revision']
        values=reply['payload']['values']
        assert values['detail_profile']=='numerical' and not values['detail_truncated']
        assert 'symbols' not in values and 'display' not in values
        for name in ('bodies','parameters','quantities','constraints','boundaries'):
            assert len(values[name])==int(values[name+'_listed'])==int(values['counts'][name]),name
        for name in ('total_energy','total_area','counts','solver','volumes_current','values_stale'):
            assert values[name]==before['payload']['values'][name],name
        before_params={p['name']:p for p in before['payload']['values']['parameters']}
        after_params={p['name']:p for p in values['parameters']}
        assert all(after_params[k]==v for k,v in before_params.items())
        assert peer.query()['payload']['values']==before['payload']['values']
        return values
    with tempfile.TemporaryDirectory() as td:
        source=(root/'fe/cube.fe').read_text()
        declarations=''.join('parameter ndp%d = %.17g\n'%(i,i+0.125) for i in range(34))
        declarations+=''.join('quantity ndq%d info_only method facet_area\n'%i for i in range(6))
        path=Path(td)/'numerical.fe'
        path.write_text(source.replace('vertices\n',declarations+'vertices\n',1))
        p=Peer(source=str(path));assert p.values()['detail_truncated']
        assert p.values()['capabilities']['state_numerical_details'] is True
        check_numerical(p)
        for payload in ({'detail_profile':'unknown'},{'detail_profile':None},
                        {'detail_profile':3},{'detail_profile':{}},
                        {'detail_profile':'numerical','elements':{'type':'vertex'}}):
            refused=detail_query(p,payload)
            assert refused['message_type']=='protocol_error',refused
            assert refused['payload']['code']=='query_state_detail_profile_unsupported'
            assert not refused['payload']['fatal']
        refused=detail_query(p,{'detail_profile':'numerical'},p.generation-1)
        assert refused['payload']['code']=='query_state_stale_request'
        assert 'detail_profile' not in p.query()['payload']['values']
        p.shutdown()
        path.write_text(source.replace('vertices\n',''.join(
            'parameter overflow%d = %d\n'%(i,i) for i in range(120))+'vertices\n',1))
        p=Peer(source=str(path))
        reply=detail_query(p,{'detail_profile':'numerical'})
        values=reply['payload']['values']
        assert values['detail_truncated'] and int(values['parameters_listed'])<int(values['counts']['parameters'])
        assert p.query()['message_type']=='state_snapshot'
        p.shutdown()
        # FIX-261: long lists stop inside the 2048-token limit, whatever an
        # entry costs. The client refuses a larger frame.
        def tokens(j):
            if isinstance(j,dict): return 1+sum(1+tokens(v) for v in j.values())
            return 1+sum(map(tokens,j)) if isinstance(j,list) else 1
        def method_model(n):
            names=['t31m%d'%i for i in range(n)]
            return source.replace('vertices\n',''.join('method_instance %s method facet_area\n'%m for m in names)
                +'quantity t31q info_only'+''.join(' global_method '+m for m in names)+'\nvertices\n',1)
        for text,ordinary,numerical in ((method_model(50),50,50),(method_model(56),0,56),(method_model(65),0,0),
                (source+'\nread\n'+''.join('t31p%d := { print 1 }\n'%i for i in range(100)),None,None)):
            path.write_text(text)
            p=Peer(source=str(path))
            for reply,want in ((p.snapshot(),ordinary),(detail_query(p,{'detail_profile':'numerical'}),numerical)):
                values=reply['payload']['values']
                assert tokens(reply)<=2048,tokens(reply)
                if want is None: continue
                assert sum(len(q['methods']) for q in values['quantities'])==want,(want,values['quantities_listed'])
                assert values['detail_truncated'] is (want==0)
            p.shutdown()
    fixture=os.environ.get('EVOLVER_STATE_DETAIL_FIXTURE')
    if fixture:
        p=Peer(source=str(Path(fixture).resolve()))
        assert p.values()['detail_truncated']
        values=check_numerical(p)
        assert len(values['parameters'])==34 and len(values['quantities'])==6
        assert len(values['constraints'])==1
        p.shutdown()
        print('PASS exact F1 generated source numerical state, load/query only')
    print('PASS bounded numerical profile, exact lists/strings, inert default, refusals and overflow')

    p=Peer(sandbox=True)
    assert p.values()['capabilities']['external_processes'] is False
    assert p.values()['capabilities']['external_processes_reason']=='--sandbox'
    for command,number in [('system "echo hi"',5901),('shell',5902),('print 1 | "echo hi"',5903)]:
        assert p.submit(command)['payload']['outcome']=='error'
        errors=[e for e in p.seen if e['message_type']=='diagnostic']
        assert errors and str(number) in str(errors),p.seen
        assert '--sandbox' in str(errors),errors
        assert p.submit('print 1')['payload']['outcome']=='ok'
    p.shutdown()
    print('PASS sandbox refuses system, shell and pipe with recovery and capability reason')
    # SE-FIT E4: --data-only loads the surface and never runs the read section.
    with tempfile.TemporaryDirectory() as folder:
        canary=Path(folder)/'canary.txt'; path=Path(folder)/'script.fe'; inner=Path(folder)/'inner.fe'
        source=(root/'fe/cube.fe').read_text().split('\nread')[0]
        tail='\nread printf "x" >>> "%s"\nr\nprintf "x" >>> "%s"\n'%(canary.as_posix(),canary.as_posix())
        path.write_text(source+tail); inner.write_text('#include "script.fe"\n')
        for data_only in (False,True):
            p=Peer(source=str(path),data_only=data_only)
            values=p.values(); caps=values['capabilities']
            assert canary.exists() is not data_only
            assert int(values['counts']['facets'])==(24 if data_only else 96),values['counts']
            assert caps.get('datafile_commands')==(False if data_only else None)
            assert p.submit('g 1')['payload']['outcome']=='ok'
            if data_only:
                for again in (path,inner):
                    assert p.submit('load "%s"'%again.as_posix())['payload']['outcome']=='ok'
                    assert int(p.values()['counts']['facets'])==24 and not canary.exists()
            p.shutdown()
            canary.unlink(missing_ok=True)
        path.write_text('load_library "none.dll"\n'+source)
        p=Peer(data_only=True); assert p.submit('load "%s"'%path.as_posix())['payload']['outcome']!='ok'
        assert '5904' in str(p.seen),p.seen
        p.shutdown()
    print('PASS data-only loads the surface, skips read sections and refuses load_library')
    # D-197: display-only constraint sampling, with exact plane references.
    def constraint_config(numbers=(1,),clip=0,resolution=16):
        values=[1,resolution,-2,2,-2,2,-2,2,clip,0]
        command='define gui_constraint_view real[10]; define gui_constraint_numbers integer[16]; '
        command+=' '.join('gui_constraint_view[%d]:=%s;'%(i+1,v) for i,v in enumerate(values))
        command+=' '.join('gui_constraint_numbers[%d]:=%d;'%(i+1,numbers[i]+1 if i<len(numbers) else 0) for i in range(16))
        return command+' showq'
    with tempfile.TemporaryDirectory() as td:
        path=Path(td)/'planes.fe'
        source=(root/'fe/cube.fe').read_text().replace('vertices\n',
            'constraint 1\nformula: x = 0\nconstraint 2 nonnegative\nformula: z = 0\nconstraint 3\nformula: y = 0\nconstraint 4\nformula: x = 0.5\n\nvertices\n',1)
        path.write_text(source)
        p=Peer(source=str(path));initial=p.values();baseline=p.display()
        sampled=p.display(constraint_config(clip=3))
        assert p.began()[-1]['payload']['encoding']=='evolver-primitives-v3'
        assert sampled.constraint_facets and len(sampled.facets)==len(baseline.facets)
        assert p.values()['total_energy']==initial['total_energy']
        assert p.values()['counts']==initial['counts']
        sampled.check_finite()
        for f in sampled.constraint_facets:
            assert f.constraint_number==1 and not f.facet_id and not any(f.edge_ids) and not any(f.vertex_ids)
            assert all(abs(pt[0])<1e-14 and pt[2]>=-1e-14 for pt in f.points)
            assert all(abs(normal[0]-1)<1e-14 for normal in f.normals)
        preview=p.began()[-1]['payload']['manifest']['constraint_preview'];builds=preview['builds']
        state=p.snapshot();query=p.query()
        assert query['state_revision']==state['state_revision'] and not p.began()
        p.display('g 10; showq')
        assert p.began()[-1]['payload']['manifest']['constraint_preview']['builds']==builds
        for invalid in ('gui_constraint_view[2]:=17', 'gui_constraint_view[4]:=-3', 'gui_constraint_numbers[1]:=-2147483648'):
            assert p.submit(invalid+'; showq')['payload']['outcome']=='error'
            assert not p.began(), 'failed sample published partial geometry'
            assert p.submit('print 111')['payload']['outcome']=='ok'
            p.display(constraint_config(clip=3))
        p.display('clip_coeff[1][1]:=0; clip_coeff[1][2]:=1; clip_coeff[1][3]:=0; clip_coeff[1][4]:=0; clip_view on; showq')
        assert all(pt[1]<=1e-14 for f in p.geometry().constraint_facets for pt in f.points)
        large=p.display('clip_view off; gui_constraint_view[1]:=0; r 5; refine edge where id imod 8 == 0; showq')
        model_count=len(large.facets)
        assert 32768<model_count<65536
        p.display(constraint_config(numbers=(1,2,3,4),resolution=64))
        preview=p.began()[-1]['payload']['manifest']['constraint_preview']
        print('transport budget: retained',model_count,'model facets; omitted partial wall layer')
        assert preview['truncated'] and not p.geometry().constraint_facets
        assert len(p.geometry().facets)==model_count, 'transport exhaustion must retain the entire model and no partial walls'
        p.display('clip_view off; gui_constraint_view[1]:=0; showq')
        assert p.began()[-1]['payload']['encoding']=='evolver-primitives-v2' and not p.geometry().constraint_facets
        p.display('load "fe/cube.fe"; showq')
        assert not p.geometry().constraint_facets
        p.shutdown()
    print('PASS constraint planes, one-sided/view clipping, finite nonselectable identities, inert queries, cache, invalid-config recovery and v2/reload compatibility')
    # D-299, FIX-641: two constraints on one wall. Clipping either by the
    # other must leave the tube whole, with only its two rims open.
    def open_rim(facets):
        tolerance=1e-6*max(abs(v) for f in facets for pt in f.points for v in pt);uses={}
        for f in facets:
            corner=[tuple(round(v/tolerance) for v in pt) for pt in f.points]
            if len(set(corner))<3:continue
            for i in range(3):
                edge=tuple(sorted((corner[i],corner[(i+1)%3])))
                uses.setdefault(edge,[]).append(sum((f.points[i][k]-f.points[(i+1)%3][k])**2 for k in range(3))**.5)
        return sum(v[0] for v in uses.values() if len(v)==1)
    def preview_of(peer):return peer.began()[-1]['payload']['manifest']['constraint_preview']
    zero=' '.join('gui_constraint_view[%d]:=0;'%i for i in range(3,9))+' showq'
    p=Peer(source='fe/channel-ellipse.fe');p.display('showq')
    assert not preview_of(p)['enabled'], 'clients that do not ask for the default keep the old behaviour'
    for clip in (3,0,-1):
        p.display(constraint_config((1,2),clip=clip,resolution=32).replace(' showq',' ')+zero)
        preview=preview_of(p);rim=open_rim(p.geometry().constraint_facets)
        assert preview['clip']==str(clip) and preview['coincident']==[{'number':'2','drawn_as':'1'}]
        assert {f.constraint_number for f in p.geometry().constraint_facets}=={1}
        assert 12.5<rim<12.6,('ragged tube wall',clip,rim)
    p.shutdown()
    os.environ['EVOLVER_CONSTRAINT_PREVIEW']='auto'
    try:
        p=Peer(source='fe/channel-ellipse.fe');baseline=p.values();p.display('showq');preview=preview_of(p)
        assert preview['enabled'] and preview['automatic'] and preview['selection']==['1','2'] and preview['clip']=='-1'
        assert preview['clipped_by']==['2'] and p.values()['total_energy']==baseline['total_energy']
        p.display(constraint_config((1,2)).replace('gui_constraint_view[1]:=1','gui_constraint_view[1]:=0').replace('gui_constraint_view[10]:=0','gui_constraint_view[10]:=1'))
        assert not preview_of(p)['enabled'], 'a decision to hide wins over the default'
        p.shutdown()
        with tempfile.TemporaryDirectory() as td:
            path=Path(td)/'formulas.fe';cube=(root/'fe/cube.fe').read_text()
            path.write_text(cube.replace('vertices\n','define vertex attribute rr real\nparameter zz=0\nconstraint 1\nformula: x - rr = 0\n'
                'constraint 2\nformula: z = -1\nconstraint 3\nformula: x/zz = 0\nconstraint 4\nformula: log(x)+y = 0\n\nvertices\n',1))
            p=Peer(source=str(path));p.display('showq');preview=preview_of(p)
            assert [c['drawable'] for c in preview['catalog']]==[False,True,True,True]
            assert preview['enabled'] and {f.constraint_number for f in p.geometry().constraint_facets}=={2,4}
            p.geometry().check_finite()
            assert p.submit('g 3')['payload']['outcome']=='ok', 'formula errors at sample points must not spoil the session'
            p.shutdown()
    finally:del os.environ['EVOLVER_CONSTRAINT_PREVIEW']
    print('PASS coincident constraints, automatic clipping, default preview, hiding and formulas that cannot be sampled')
    p=Peer(source='fe/vanetank.fe');baseline=p.values()
    p.display(constraint_config((1,2,3),clip=2,resolution=32))
    assert {f.constraint_number for f in p.geometry().constraint_facets}=={1,2,3}
    assert p.values()['total_energy']==baseline['total_energy'] and p.values()['counts']==baseline['counts']
    p.display(' '.join('gui_constraint_view[%d]:=0;'%i for i in range(3,9))+' showq')
    print('default tank preview triangles',len(p.geometry().constraint_facets))
    assert not p.began()[-1]['payload']['manifest']['constraint_preview']['truncated']
    # D-199: test the actual preview against the independent axial-strip
    # distance, including triangle interiors at the perpendicular joins.
    import math
    def vane_residual(point,number):
        xx,yy,zz=point
        normal,radial=(xx,yy) if number==2 else (yy,xx)
        distance=min(max(0,abs(radial)-.15)**2+max(0,zz-.95)**2,
                     max(0,zz+.6)**2,max(0,.95-zz)**2)
        return abs(math.sqrt(normal*normal+distance)-.02)
    def tank_value(point):
        xx,yy,zz=point
        return 1-xx*xx-yy*yy-4*max(0,abs(zz)-.6)**2
    vertices=[];interiors=[]
    for facet in p.geometry().constraint_facets:
        if facet.constraint_number not in (2,3):continue
        # Tank clipping creates interpolated boundary points; assess the
        # junctions away from that independent clipping approximation.
        if min(tank_value(point) for point in facet.points)<.05:continue
        vertices.extend(vane_residual(point,facet.constraint_number) for point in facet.points)
        centre=tuple(sum(point[k] for point in facet.points)/3 for k in range(3))
        interiors.append(vane_residual(centre,facet.constraint_number))
    print('constraint junction residuals vertices=',max(vertices),'interiors=',max(interiors))
    assert max(vertices)<1e-7, 'preview roots must lie on the engine constraint'
    assert max(interiors)<.004, 'preview triangles must not bridge the right-angle notch with large shoulders'
    first=p.began()[-1]['payload']['manifest']['constraint_preview']['builds']
    p.display('WV:=0.16; showq')
    assert int(p.began()[-1]['payload']['manifest']['constraint_preview']['builds'])>int(first)
    p.display(constraint_config((1,2,3),clip=2,resolution=64))
    assert not p.began()[-1]['payload']['manifest']['constraint_preview']['truncated']
    assert int(p.began()[-1]['payload']['manifest']['constraint_preview']['resolution'])<64
    assert len(p.geometry().constraint_facets)<=32768 and len(p.geometry().facets)==12
    p.shutdown()
    print('PASS tank catalog, unchanged energy/counts, parameter cache invalidation and complete lower-resolution fallback')
    p=Peer(source='fe/vanetank-zero-thickness.fe');baseline=p.values()
    p.display('showq')
    preview=p.began()[-1]['payload']['manifest']['constraint_preview']
    # Named constraints are numbered by the engine: 2.30c gave the first
    # name slot 0 (xzero 6, yzero 7), 2.70a counts on from constraint 1.
    named={c['name']:int(c['number']) for c in preview['catalog'] if 'name' in c}
    XZ,YZ=named['xzero'],named['yzero']
    assert preview['selection']==['1',str(XZ),str(YZ)] and preview['clip']=='2'
    assert not preview['enabled']
    p.display('gui_constraint_view[1]:=1; showq')
    scene=p.geometry();preview=p.began()[-1]['payload']['manifest']['constraint_preview']
    assert not preview['truncated'] and {f.constraint_number for f in scene.constraint_facets}=={1,XZ,YZ}
    assert p.values()['total_energy']==baseline['total_energy'] and p.values()['counts']==baseline['counts']
    # Independent finite vane geometry: axial strip, bottom cap, top cap.
    # Triangle interiors must stay in that union, not bridge its openings.
    areas={XZ:[0,0,0],YZ:[0,0,0]};tank_area=0
    for f in scene.constraint_facets:
        a=[f.points[1][k]-f.points[0][k] for k in range(3)]
        b=[f.points[2][k]-f.points[0][k] for k in range(3)]
        area=sum((a[(k+1)%3]*b[(k+2)%3]-a[(k+2)%3]*b[(k+1)%3])**2 for k in range(3))**.5/2
        if f.constraint_number==1:
            tank_area+=area
            continue
        centre=tuple(sum(pt[k] for pt in f.points)/3 for k in range(3))
        for pt in list(f.points)+[centre]:
            normal,radial=(pt[0],pt[1]) if f.constraint_number==XZ else (pt[1],pt[0])
            assert abs(normal)<1e-12 and tank_value(pt)>-1e-7
            assert abs(radial)<=.15+1e-12 or pt[2]<=-.6+1e-12 or pt[2]>=.95-1e-12
        region=0 if centre[2]<-.6 else 2 if centre[2]>.95 else 1
        areas[f.constraint_number][region]+=area
    assert all(all(area>.01 for area in regions) for regions in areas.values()),areas
    eccentricity=math.sqrt(.75)
    exact_area=2*math.pi*1.2+2*math.pi*(1+.25/eccentricity*math.atanh(eccentricity))
    assert abs(tank_area/exact_area-1)<.005, 'tank shell must not self-clip against its duplicate equation'
    print('zero-thickness tank display area',tank_area,'analytic',exact_area,'vane region areas',areas)
    builds=int(preview['builds'])
    p.display('gui_constraint_patches[2][4]:=-0.1; showq')
    assert int(p.began()[-1]['payload']['manifest']['constraint_preview']['builds'])>builds
    assert p.submit('gui_constraint_patches[2][4]:=1; showq')['payload']['outcome']=='error'
    assert not p.began()
    p.display('gui_constraint_patches[2][4]:=-0.15; showq')
    # D-222: the patch array may have more than 16 rows (up to 1024); the
    # resize keeps rows 1-16 and row 17 is read like any other row.
    before=len(p.geometry().constraint_facets);builds=int(p.began()[-1]['payload']['manifest']['constraint_preview']['builds'])
    p.display('define gui_constraint_patches real[17][7]; '+' '.join(
        'gui_constraint_patches[17][%d]:=gui_constraint_patches[2][%d];'%(k,k) for k in range(1,8))+' showq')
    assert int(p.began()[-1]['payload']['manifest']['constraint_preview']['builds'])>builds
    assert len(p.geometry().constraint_facets)>before,'row 17 draws its (duplicate) patch'
    assert p.values()['total_energy']==baseline['total_energy']
    assert p.submit('gui_constraint_patches[17][1]:=9999; showq')['payload']['outcome']=='error'
    assert not p.began()
    p.display('gui_constraint_patches[17][1]:=0; showq')
    assert len(p.geometry().constraint_facets)==before
    assert p.submit('define gui_constraint_patches real[1025][7]; showq')['payload']['outcome']=='error'
    p.display('define gui_constraint_patches real[16][7]; showq')
    assert len(p.geometry().constraint_facets)==before
    p.shutdown()
    print('PASS zero-thickness tank defaults, both finite vane planes and all three regions, unchanged solver state, patch cache invalidation and error recovery')
    # VP3 prerequisite: the bridge publishes constraint classes from the
    # engine's edge membership and active endpoint constraint maps.
    p=Peer(source='fe/mound.fe')
    snap=p.display()
    def constraint_edges(snap):
        return {eid for f in snap.facets for eid,t in zip(f.edge_ids,f.etypes)
                if t & 0x20}
    initial=constraint_edges(snap)
    assert len(initial)==4,('mound contact edges',len(initial))
    assert p.submit('unset edge constraint 1')['payload']['outcome']=='ok'
    assert not constraint_edges(p.display()),'vertex membership alone classified an edge'
    assert p.submit('set edge constraint 1 where id <= 4')['payload']['outcome']=='ok'
    assert constraint_edges(p.display())==initial,'restored edge membership lost classification'
    assert not constraint_edges(p.display('show edges where id > 4')),'hidden contact edges became visible'
    assert p.submit('show edges')['payload']['outcome']=='ok'
    assert p.submit('unset vertex constraint 1')['payload']['outcome']=='ok'
    assert not constraint_edges(p.display()),'inactive endpoints classified a constraint edge'
    p.shutdown()
    print('PASS engine constraint edge classes require edge membership and active endpoints')
    with tempfile.TemporaryDirectory() as td:
        path=Path(td)/'guard.fe'
        source=(root/'fe/mound.fe').read_text()
        source=source.replace('vertices\n','constraint 2 nonnegative\nformula: z = -2\n\nvertices\n',1)
        path.write_text(source)
        p=Peer(source=str(path))
        assert p.submit('unset edge constraint 1; unset vertex constraint 1; '
                        'set vertex constraint 2; set edge constraint 2')['payload']['outcome']=='ok'
        assert not constraint_edges(p.display()),'inactive one-sided guard classified as contact'
        assert p.submit('set vertex z z-2; recalc')['payload']['outcome']=='ok'
        assert constraint_edges(p.display()),'active one-sided guard lost classification'
        p.shutdown()
    print('PASS constraint geometry distinguishes inactive and active one-sided guards')
    p=Peer()
    assert p.submit('printf "MEMORY_USED %.17g\\n", memory_used')['payload']['outcome']=='ok'
    p.shutdown()
    memory=re.search(rb'MEMORY_USED ([0-9.eE+-]+)',bytes(p.output[0]))
    assert memory and float(memory.group(1))>0,'memory_used did not report allocated bytes'
    print('PASS memory_used returns allocated bytes and preserves the command boundary')
    p=Peer()
    assert p.submit('')['payload']['outcome']=='ok'
    assert p.submit('   print 11223')['payload']['outcome']=='ok'
    assert p.submit('g 10\nr\ng 10')['payload']['outcome']=='ok'
    assert p.submit('printf "REAL %.17g %d %d %d\\n",total_energy,vertex_count,edge_count,facet_count')['payload']['outcome']=='ok'
    assert p.submit('printf "'+('x'*20000)+'"')['payload']['outcome']=='ok'
    assert p.submit('this_is_not_a_command')['payload']['outcome']=='error'
    assert p.submit('print 12345')['payload']['outcome']=='ok'
    assert p.submit('printf "Enter command: \\nGraphics command: \\nmore> \\n"')['payload']['outcome']=='ok'
    finished=p.submit('print 54321')
    assert finished['payload']['outcome']=='ok'
    p.send('cancel_request',{},request_id=str(p.request),
           execution_id=finished['execution_id'],
           model_generation=str(p.generation))
    with tempfile.TemporaryDirectory(prefix='evolver bridge ') as directory:
        nested=Path(directory)/'nested.cmd'; nested.write_text('print 13579\n')
        path=Path(directory)/'input \u03a9 \u6f22.cmd'
        path.write_text('print 24680\nread "'+nested.as_posix()+'"\n')
        out=Path(directory)/'output \u03a9 \u6f22.txt'
        assert p.submit('read "'+path.as_posix()+'"')['payload']['outcome']=='ok'
        assert p.submit('read "'+(Path(directory)/'missing.cmd').as_posix()+'"')['payload']['outcome']=='error'
        assert p.submit('print 11224')['payload']['outcome']=='ok'
        assert p.submit('print 98765 >>> "'+out.as_posix()+'"')['payload']['outcome']=='ok'
        assert '98765' in out.read_text()
        assert p.submit('load "'+(root/'fe/cube.fe').as_posix()+'"')['payload']['outcome']=='ok'
    p.shutdown()
    text=bytes(p.output[0])
    assert b'REAL 4.904653762656122 50 144 96' in text
    assert b'x'*20000 in text
    assert b'24680' in text and b'13579' in text and b'12345' in text
    print('PASS real cube multiline, MOREIN/chunk assembly, parser error recovery, READ, redirection, load, clean shutdown')
    p=Peer()
    p.request+=1
    p.send('submit_input',dict(input_context='main',text='g 1000000\nprint 99999',chunk_index='0',final=True),
           request_id=str(p.request),model_generation=str(p.generation))
    started=p.until('command_started')
    p.send('cancel_request',{},request_id=str(p.request),
           execution_id=started['execution_id'],model_generation=str(p.generation))
    assert p.until('cancel_ack')['payload']['status']=='observed'
    assert p.until('command_finished')['payload']['outcome']=='cancelled'
    assert p.submit('print 67890')['payload']['outcome']=='ok'
    p.shutdown()
    assert b'67890' in bytes(p.output[0])
    assert b'Enter command: print 99999' not in bytes(p.output[0])
    print('PASS cooperative iteration Stop acknowledges and later valid command runs')
    p=Peer()
    p.request+=1
    p.send('submit_input',dict(input_context='main',text='s',chunk_index='0',final=True),
           request_id=str(p.request),model_generation=str(p.generation))
    graphics=p.until('input_needed')
    assert graphics['payload']['input_context']=='graphics'
    assert graphics['payload']['text']=='Graphics command: '
    fields={key:graphics[key] for key in ('request_id','execution_id','model_generation','prompt_id')}
    p.send('prompt_reply',dict(input_context='graphics',text='q'),**fields)
    assert p.until('command_finished')['payload']['boundary']=='READY_MAIN'
    assert p.submit('print 56789')['payload']['outcome']=='ok'
    p.shutdown();print('PASS graphics q returns to the surface and later command works')
    p=Peer()
    p.request+=1
    p.send('submit_input',dict(input_context='main',text='s',chunk_index='0',final=True),
           request_id=str(p.request),model_generation=str(p.generation))
    graphics=p.until('input_needed')
    p.send('cancel_request',{},request_id=graphics['request_id'],
           execution_id=graphics['execution_id'],model_generation=graphics['model_generation'])
    assert p.until('cancel_ack')['payload']['status']=='observed'
    assert p.until('command_finished')['payload']['outcome']=='cancelled'
    assert p.submit('print 24681')['payload']['outcome']=='ok'
    p.shutdown();print('PASS Stop unwinds pending graphics prompt within C and recovers')
    p=Peer()
    p.request+=1
    p.send('submit_input',dict(input_context='main',text='subcommand',chunk_index='0',final=True),
           request_id=str(p.request),model_generation=str(p.generation))
    sub=p.until('input_needed')
    assert sub['payload']['input_context']=='subshell'
    fields={key:sub[key] for key in ('request_id','execution_id','model_generation','prompt_id')}
    p.send('prompt_reply',dict(input_context='subshell',text='q'),**fields)
    assert p.until('command_finished')['payload']['boundary']=='READY_MAIN'
    assert p.submit('print 76543')['payload']['outcome']=='ok'
    p.shutdown();print('PASS subshell q returns to surface and later command works')
    p=Peer()
    p.request+=1
    p.send('submit_input',dict(input_context='main',text='j',chunk_index='0',final=True),
           request_id=str(p.request),model_generation=str(p.generation))
    value=p.until('input_needed')
    assert value['payload']['input_context']=='other'
    assert value['payload']['text'].startswith('Enter temperature for jiggling')
    fields={key:value[key] for key in ('request_id','execution_id','model_generation','prompt_id')}
    p.send('prompt_reply',dict(input_context='other',text='0'),**fields)
    assert p.until('command_finished')['payload']['outcome']=='ok'
    assert p.submit('print 65432')['payload']['outcome']=='ok'
    p.shutdown();print('PASS value prompt carries exact text and later command works')
    p=Peer()
    p.request+=1
    p.send('submit_input',dict(input_context='main',text='printf "first ',chunk_index='0',final=True),
           request_id=str(p.request),model_generation=str(p.generation))
    more=p.until('input_needed')
    assert more['payload']['input_context']=='continuation'
    fields={key:more[key] for key in ('request_id','execution_id','model_generation','prompt_id')}
    p.send('prompt_reply',dict(input_context='continuation',text='second"'),**fields)
    assert p.until('command_finished')['payload']['outcome']=='ok'
    assert p.submit('print 54320')['payload']['outcome']=='ok'
    p.shutdown();print('PASS continuation prompt and later command work')
    p=Peer()
    p.request+=1
    p.send('submit_input',dict(input_context='main',text='subcommand',chunk_index='0',final=True),
           request_id=str(p.request),model_generation=str(p.generation))
    sub=p.until('input_needed')
    fields={key:sub[key] for key in ('request_id','execution_id','model_generation','prompt_id')}
    p.send('prompt_reply',dict(input_context='subshell',text='this_is_not_a_command'),**fields)
    assert p.until('command_finished')['payload']['outcome']=='error'
    assert p.submit('print 43210')['payload']['outcome']=='ok'
    p.shutdown();print('PASS nested recoverable error ends execution and later command works')
    p=Peer(False)
    prompt=p.until('input_needed')
    fields={key:prompt[key] for key in ('request_id','execution_id','model_generation','prompt_id')}
    p.send('prompt_reply',dict(input_context='file_name',text=str(root/'fe/cube.fe')),**fields)
    assert p.until('command_finished')['payload']['boundary']=='READY_MAIN'
    p.shutdown();print('PASS NO_MODEL filename reply and real startup completion')
    p=Peer()
    assert p.submit('q')['payload']['boundary']=='NO_MODEL'
    prompt=p.until('input_needed')
    fields={key:prompt[key] for key in ('request_id','execution_id','model_generation','prompt_id')}
    p.send('prompt_reply',dict(input_context='file_name',text='q'),**fields)
    assert p.until('command_finished')['payload']['boundary']=='STOPPED'
    assert p.p.wait(timeout=5)==0;p.close()
    print('PASS q leaves surface and second q completes at STOPPED')
    p=Peer()
    start=p.snapshot()
    values=start['payload']['values']
    assert start['payload']['state']=='READY_MAIN',start
    assert start['payload']['real_format']=={'kind':'double','bytes':'8',
        'decimal_digits':'17','radix':'2','nan':'nan','positive_infinity':'+inf',
        'negative_infinity':'-inf'},start['payload']['real_format']
    # The required keys, by value. `counts` is an object a later phase may add
    # an optional key to (phase 15 added `constraints` and `boundaries`), so
    # this checks the contract - every required key, with its value - rather
    # than refusing an additive field the envelope rule allows.
    assert dict((k,values['counts'][k]) for k in
        ('vertices','edges','facets','bodies','facetedges','quantities','parameters'))==         {'vertices':'14','edges':'36','facets':'24','bodies':'1','facetedges':'72',
         'quantities':'0','parameters':'1'},values['counts']
    assert values['counts']['constraints']=='0' and            values['counts']['boundaries']=='0',values['counts']
    assert values['total_energy']=='6' and values['representation']=='soapfilm'
    assert values['model_type']=='linear' and values['model_present'] is True
    assert values['capabilities']['body_volumes'] is True
    assert values['capabilities']['torus'] is False
    assert values['capabilities']['torus_duplication'] is False
    assert values['detail_truncated'] is False
    revision=int(start['state_revision'])
    p.submit('g 10')
    after=p.snapshot()
    assert int(after['state_revision'])>revision,after['state_revision']
    assert after['payload']['values']['total_energy']=='5.1124931277273999',\
        after['payload']['values']['total_energy']
    p.submit('r');p.submit('g 10')
    refined=p.values()
    assert refined['counts']['vertices']=='50' and refined['counts']['edges']=='144'
    assert refined['counts']['facets']=='96'
    assert refined['total_energy']=='4.904653762656122',refined['total_energy']
    body=refined['bodies'][0]
    # The retained CLI baseline prints 15 significant digits; the published
    # strings carry the full 17, so compare numerically at 1e-12 relative.
    assert abs(float(body['volume'])-1.00000000429515)<=1e-12,body['volume']
    assert abs(float(body['pressure'])-3.270893738132949)<=1e-12*3.3,body['pressure']
    assert body['fixed_volume'] is True and body['target_volume']=='1'
    # A query at a safe boundary answers with the same values and does not
    # advance the state revision, so it cannot have changed solver state.
    reply=p.query()
    assert reply['request_id']==str(p.request),reply
    assert reply['payload']['values']['total_energy']==refined['total_energy']
    assert reply['payload']['values']['counts']==refined['counts']
    assert reply['state_revision']==p.snapshot()['state_revision']
    energy_before=refined['total_energy']
    p.submit('printf "AFTERQUERY %.17g %d\\n",total_energy,facet_count')
    assert p.values()['total_energy']==energy_before
    assert p.values()['counts']==refined['counts']
    # A recoverable error leaves one coherent boundary snapshot, not a partial.
    errored=p.submit('this_is_not_a_command')
    assert errored['payload']['outcome']=='error'
    assert p.values()['counts']==refined['counts']
    assert p.values()['total_energy']==energy_before
    # Numeric no-op: submit the engine's own published decimal string back.
    p.submit('ideal_rad := 1/3')
    published=[q for q in p.values()['parameters'] if q['name']=='ideal_rad'][0]['value']
    assert len(published)>=17,published
    p.submit('ideal_rad := '+published)
    again=[q for q in p.values()['parameters'] if q['name']=='ideal_rad'][0]['value']
    assert again==published,(published,again)
    p.shutdown()
    assert b'AFTERQUERY 4.904653762656122 96' in bytes(p.output[0])
    print('PASS boundary snapshots reconcile counts/values/capabilities, query is '
          'inert, error stays coherent and a numeric no-op is exact')
    p=Peer()
    p.request+=1
    p.send('submit_input',dict(input_context='main',text='g 1000000',chunk_index='0',final=True),
           request_id=str(p.request),model_generation=str(p.generation))
    started=p.until('command_started')
    p.request+=1
    p.send('query_state',{},request_id=str(p.request),model_generation=str(p.generation))
    refusal=p.until('protocol_error')
    assert refusal['payload']=={'code':'query_state_not_at_safe_boundary','fatal':False},refusal
    p.send('cancel_request',{},request_id=started['request_id'],
           execution_id=started['execution_id'],model_generation=str(p.generation))
    p.until('command_finished')
    p.request+=1
    p.send('query_state',{},request_id='1',model_generation=str(p.generation))
    stale=p.until('protocol_error')
    assert stale['payload']=={'code':'query_state_stale_request','fatal':False},stale
    p.request+=1
    p.send('query_state',{},request_id=str(p.request),model_generation='99')
    stale=p.until('protocol_error')
    assert stale['payload']=={'code':'query_state_stale_request','fatal':False},stale
    assert p.submit('print 31415')['payload']['outcome']=='ok'
    assert p.query()['payload']['values']['model_present'] is True
    p.shutdown()
    print('PASS query is refused while executing and for stale request/generation, '
          'and the session keeps working')
    p=Peer(True,'fe/mound.fe')
    values=p.snapshot()['payload']['values']
    angle=[q for q in values['parameters'] if q['name']=='angle'][0]
    assert angle['value']=='90' and angle['type']=='real',angle
    assert values['capabilities']['gravity'] is True
    assert values['capabilities']['torus'] is False
    assert values['representation']=='soapfilm'
    assert values['total_energy']=='5' and values['counts']['vertices']=='18'
    assert values['counts']['edges']=='40' and values['counts']['facets']=='24'
    p.submit('angle := 60')
    assert [q for q in p.values()['parameters'] if q['name']=='angle'][0]['value']=='60'
    p.shutdown();print('PASS mound.fe publishes its declared parameter and edits apply')
    p=Peer(True,'fe/twointor.fe')
    values=p.snapshot()['payload']['values']
    assert values['capabilities']['torus'] is True
    assert values['capabilities']['torus_duplication'] is True
    assert dict((k,values['counts'][k]) for k in
        ('vertices','edges','facets','bodies','facetedges','quantities','parameters'))==         {'vertices':'26','edges':'96','facets':'72','bodies':'2','facetedges':'216',
         'quantities':'0','parameters':'0'},values['counts']
    assert values['total_energy']=='3.348076211353316',values['total_energy']
    assert len(values['bodies'])==int(values['bodies_listed'])
    p.shutdown();print('PASS twointor.fe publishes torus capability enablement and bodies')
    p=Peer(True,'fe/simplex3.fe')
    values=p.snapshot()['payload']['values']
    assert values['representation']=='simplex' and values['space_dimension']=='4'
    assert values['total_energy']=='0.99999999999999989',values['total_energy']
    assert values['counts']['vertices']=='5' and values['counts']['facets']=='5'
    assert values['bodies'][0]['volume']=='0.041666666666666664',values['bodies'][0]
    # Every operation command.c/modify.c/veravg.c refuse for the simplex model
    # is reported unavailable rather than offered and then rejected.
    for unavailable in ('gravity','model_order_change','edge_popping','vertex_popping',
                        'triangle_weeding','skinny_subdivide','notching',
                        'vertex_averaging','areaweed','edge_divide','rebody'):
        assert values['capabilities'][unavailable] is False,unavailable
    assert values['capabilities']['body_volumes'] is True
    p.shutdown();print('PASS simplex representation disables the operations the engine refuses')
    p=Peer(True,'fe/slidestr.fe')
    values=p.snapshot()['payload']['values']
    assert values['representation']=='string'
    assert values['capabilities']['vertex_averaging'] is True
    assert values['total_energy']=='6.9710537227038802',values['total_energy']
    assert values['counts']['vertices']=='7' and values['counts']['edges']=='5'
    p.shutdown();print('PASS string representation is published from web')
    p=Peer()
    p.submit('quadratic')
    values=p.values()
    assert values['model_type']=='quadratic',values['model_type']
    assert values['counts']['vertices']=='50' and values['counts']['edges']=='36'
    assert values['counts']['facets']=='24' and values['total_energy']=='6'
    p.submit('linear')
    values=p.values()
    assert values['model_type']=='linear'
    assert values['counts']['vertices']=='14' and values['total_energy']=='6'
    p.shutdown();print('PASS model type follows the engine model order')
    p=Peer(False)
    prompt=p.until('input_needed')
    p.request+=1
    p.send('query_state',{},request_id=str(p.request),model_generation=str(p.generation))
    refusal=p.until('protocol_error')
    assert refusal['payload']=={'code':'query_state_not_at_safe_boundary','fatal':False},refusal
    fields={key:prompt[key] for key in ('request_id','execution_id','model_generation','prompt_id')}
    p.send('prompt_reply',dict(input_context='file_name',text=str(root/'fe/cube.fe')),**fields)
    p.until('command_finished')
    assert p.snapshot()['payload']['values']['model_present'] is True
    p.shutdown();print('PASS query is refused at a pending NO_MODEL prompt and works after load')
    # ---- phase 08: geometry capture -------------------------------------
    p=Peer()
    snap=p.display()
    begin=p.began()[-1]
    manifest=begin['payload']['manifest']
    assert begin['payload']['encoding']=='evolver-primitives-v2',begin
    assert manifest['coordinate_space']=='model_display'
    assert manifest['coordinate_type']=='float64_be'
    assert manifest['approximate'] is True and manifest['truncated'] is False
    assert manifest['representation']=='soapfilm' and manifest['model_type']=='linear'
    assert manifest['dropped_nonfinite']=='0'
    # graphgen owns clipping/wrapping/copies; the manifest names what it did.
    assert 'homogeneous_normalize' in manifest['transforms_applied']
    assert 'torus_wrap' not in manifest['transforms_applied']
    assert 'view_transform_copies' not in manifest['transforms_applied']
    assert len(snap.facets)==24 and len(snap.edges)==0,(len(snap.facets),len(snap.edges))
    assert manifest['facet_count']=='24' and manifest['edge_count']=='0'
    assert snap.space_dimension==3 and snap.coordinates_emitted==3
    snap.check_finite()
    # A loaded cube.fe is the unit cube, so every primitive lies in [0,1]^3.
    assert all(-1e-12<=lo and hi<=1+1e-12 for lo,hi in snap.bounds()),snap.bounds()
    # Transform display is on by default, but cube.fe declares no transform
    # group, so the only copy is the identity and nothing is duplicated.
    assert manifest['transform_count']=='1',manifest['transform_count']
    assert snap.transform_indices()<={-1,0},snap.transform_indices()
    assert all(f.facet_id for f in snap.facets),'facet primitives lost their source ID'
    assert all(all(v for v in f.vertex_ids) for f in snap.facets)
    assert len({f.facet_id for f in snap.facets})==24,'facet IDs are not distinct'
    # The published corners agree with the engine's authoritative coordinates.
    p.submit('printf "V1 %.17g %.17g %.17g\\n",vertex[1].x,vertex[1].y,vertex[1].z')
    p.shutdown()
    text=bytes(p.output[0])
    authoritative=tuple(float(v) for v in
        text.split(b'V1 ')[1].split(b'\n')[0].split())
    assert any(all(abs(c[k]-authoritative[k])<=1e-12 for k in range(3))
               for f in snap.facets for c in f.points),authoritative
    print('PASS cube soapfilm snapshot: mapped source IDs, finite bounded '
          'primitives, declared coordinate space, authoritative corner match')
    p=Peer(True,'fe/slidestr.fe')
    snap=p.display()
    manifest=p.began()[-1]['payload']['manifest']
    assert manifest['representation']=='string'
    # The string model draws its edges, so the edge section is the populated one.
    assert len(snap.edges)>0 and len(snap.facets)==0,(len(snap.edges),len(snap.facets))
    snap.check_finite()
    assert all(e.edge_id for e in snap.edges)
    assert all(e.vertex_ids[0] and e.vertex_ids[1] for e in snap.edges)
    assert manifest['space_dimension']=='2' and manifest['coordinates_emitted']=='2'
    assert snap.transform_indices()<={-1,0},snap.transform_indices()
    p.shutdown();print('PASS string model publishes mapped edge primitives')
    p=Peer(True,'fe/twointor.fe')
    snap=p.display()
    manifest=p.began()[-1]['payload']['manifest']
    assert 'torus_wrap' in manifest['transforms_applied'],manifest
    assert snap.flags & geometry_fixture.F_TORUS
    # The engine never runs ask_wrap_display()'s stdin dialog, so the mode
    # stays as the datafile left it; the manifest reports it either way.
    assert manifest['torus_display_mode'] in         ('default','raw','clipped','connected'),manifest
    assert len(snap.facets)>0
    snap.check_finite()
    p.shutdown();print('PASS periodic model marks torus wrapping as already applied')
    p=Peer()
    flat=p.display()
    curved=p.display('quadratic')
    manifest=p.began()[-1]['payload']['manifest']
    assert manifest['model_type']=='quadratic',manifest
    # The quadratic model is tessellated for display: more primitives than the
    # linear facet count, which is exactly the approximation this route carries.
    assert len(curved.facets)>len(flat.facets),(len(flat.facets),len(curved.facets))
    curved.check_finite()
    assert all(-1e-12<=lo and hi<=1+1e-12 for lo,hi in curved.bounds()),curved.bounds()
    p.shutdown();print('PASS curved model tessellates into finite bounded primitives')
    p=Peer(True,'fe/simplex3.fe')
    snap=p.display()
    manifest=p.began()[-1]['payload']['manifest']
    assert manifest['representation']=='simplex'
    assert manifest['space_dimension']=='4' and manifest['coordinates_emitted']=='3'
    assert snap.space_dimension==4 and snap.coordinates_emitted==3
    snap.check_finite()
    p.shutdown();print('PASS four-dimensional model declares the dropped component')
    p=Peer(True,'fe/phelanc.fe')
    plain=p.display()
    assert p.began()[-1]['payload']['manifest']['transform_count']=='1'
    assert 'view_transform_copies' not in \
        p.began()[-1]['payload']['manifest']['transforms_applied']
    snap=p.display('transform_depth 2; transforms on; autodisplay on')
    manifest=p.began()[-1]['payload']['manifest']
    assert manifest['transforms_shown'] is True
    assert int(manifest['transform_count'])>1,manifest['transform_count']
    assert 'view_transform_copies' in manifest['transforms_applied'],manifest
    assert len(snap.facets)>len(plain.facets),(len(plain.facets),len(snap.facets))
    assert snap.flags & geometry_fixture.F_COPIES
    # Transformed copies are distinguishable from the original and from each
    # other, and they keep the source element ID they were copied from.
    indices=snap.transform_indices()
    assert len(indices)>1,indices
    assert all(0<=i<int(manifest['transform_count']) for i in indices),\
        (sorted(indices),manifest['transform_count'])
    assert all(f.facet_id for f in snap.facets)
    snap.check_finite()
    p.shutdown();print('PASS transformed copies carry a distinct copy index and '
                       'their source element ID')
    p=Peer()
    small=p.display()
    assert p.began()[-1]['payload']['chunk_count']=='1'
    # Three refinements take the snapshot well past one 65,536-byte chunk, so
    # the multi-chunk transaction, its ordering and its byte accounting are
    # exercised against the real engine rather than a fixture stream.
    big=p.display('r; r; r; autodisplay on')
    begin=p.began()[-1]
    chunks,size=int(begin['payload']['chunk_count']),int(begin['payload']['byte_count'])
    assert chunks>1,chunks
    assert size==len(p.d.visible)==64+240*len(big.facets)+88*len(big.edges)
    assert chunks==(size+65535)//65536,(chunks,size)
    assert len(big.facets)==64*len(small.facets),(len(small.facets),len(big.facets))
    assert begin['payload']['manifest']['facet_count']==str(len(big.facets))
    big.check_finite()
    assert all(-1e-12<=lo and hi<=1+1e-12 for lo,hi in big.bounds()),big.bounds()
    assert len({f.facet_id for f in big.facets})==len(big.facets)
    p.shutdown();print('PASS a refined surface streams as an ordered multi-chunk '
                       'transaction with exact byte accounting')
    # ---- induced capture failure ----------------------------------------
    p=Peer()
    good=p.display()
    revision=int(p.began()[-1]['geometry_revision'])
    # A show expression that divides by zero on facet 3 raises a recoverable
    # error from inside graphgen, after two facets are already buffered. The
    # capture backend is installed at that moment and the longjmp skips its
    # own restore, so this exercises the recovery path, not a clean return.
    failed=p.submit('show facets where 1/(id-3) > 0')
    assert failed['payload']['outcome']=='error',failed
    assert not p.began(),'a failed capture published geometry'
    assert p.d.pending is None,'a partial snapshot transaction was left open'
    assert any(e['message_type']=='diagnostic' and
               'Division by zero' in e['payload']['text'] for e in p.seen)
    # The partial capture is unreachable: nothing was begun, so the client has
    # no route to any of the two facets that had already been buffered.
    assert p.submit('print 70707')['payload']['outcome']=='ok'
    assert not p.began()
    # Callbacks were restored at the recovery target, so an exporter still
    # runs, writes a real file, and publishes no geometry of its own.
    valid=p.answer('show facets where 1')
    assert valid['payload']['outcome']=='ok',valid
    with tempfile.TemporaryDirectory(prefix='evolver geometry ') as directory:
        out=Path(directory)/'after failure.ps'
        assert p.submit('postscript "'+out.as_posix()+'"')['payload']['outcome']=='ok'
        assert out.exists() and out.stat().st_size>0,out
        assert not p.began(),'an exporter published a geometry snapshot'
        assert out.read_bytes().startswith(b'%!PS'),out.read_bytes()[:16]
    # Capture works again and its revision advances past the last committed one.
    again=p.display()
    assert int(p.began()[-1]['geometry_revision'])>revision
    assert len(again.facets)==len(good.facets)
    again.check_finite()
    assert p.submit('print 80808')['payload']['outcome']=='ok'
    p.shutdown()
    assert b'70707' in bytes(p.output[0]) and b'80808' in bytes(p.output[0])
    print('PASS induced mid-capture failure publishes nothing, restores the '
          'export callbacks and the next capture succeeds')
    # ---- D-204: live geometry while a command runs ----------------------
    p=Peer()
    p.display()
    assert p.values()['capabilities']['live_geometry'] is True
    before=int(p.snapshot()['state_revision'])
    finished=p.submit('r; r; r; r; g 300')
    assert finished['payload']['outcome']=='ok',finished
    kinds=[e['message_type'] for e in p.seen]
    boundary=kinds.index('state_invalidated')
    begins=p.began()
    live=[e for e in begins if e['payload'].get('provisional')]
    assert live,'a long execution published no live frame'
    # Live frames come before the boundary, keep the pre-command state
    # revision, and the boundary still publishes one final unmarked frame.
    assert all(p.seen.index(e)<boundary for e in live)
    assert all(int(e['state_revision'])==before for e in live)
    assert all(e['payload']['provisional'] is True for e in live)
    final=begins[-1]
    assert 'provisional' not in final['payload'] and p.seen.index(final)>boundary
    assert int(final['state_revision'])>before
    revisions=[int(e['geometry_revision']) for e in begins]
    assert revisions==sorted(set(revisions)),revisions
    assert len(p.geometry().facets)==24*4**4
    live_count=len(live)
    # A quick command sends only its boundary frame.
    assert p.submit('g 1')['payload']['outcome']=='ok'
    assert not any(e['payload'].get('provisional') for e in p.began())
    assert len(p.began())==1
    # A failing execution may have shown live frames, but its boundary
    # publishes no final frame (the D-026 discard rule is unchanged).
    assert p.submit('livezero := 0')['payload']['outcome']=='ok'
    failed=p.submit('g 300; print 1/livezero')
    assert failed['payload']['outcome']=='error',failed
    assert all(e['payload'].get('provisional') for e in p.began())
    assert p.d.pending is None
    p.shutdown()
    print('PASS live geometry: %d provisional frame(s) before the boundary, '
          'one final frame after it, none for a quick command'%live_count)
    p=Peer()
    p.display()
    first=p.began()[-1]
    assert first['model_generation']==str(p.generation)
    assert p.d.visible is not None
    generation=p.generation
    # A load replaces the model. The fixture decoder rejects any geometry from
    # a stale generation and drops the visible snapshot on model_replaced, so
    # reaching the assertions below is itself part of the check.
    assert p.submit('load "'+(root/'fe/mound.fe').as_posix()+'"')['payload']['outcome']=='ok'
    assert p.generation>generation,(generation,p.generation)
    assert all(e['model_generation']==str(p.generation) for e in p.began())
    assert all(e['geometry_revision']=='1' for e in p.began()),p.began()
    snap=p.display()
    assert p.began()[-1]['model_generation']==str(p.generation)
    assert len(snap.facets)>0
    snap.check_finite()
    assert snap.transform_indices()<={-1,0}
    p.shutdown();print('PASS model replacement retargets geometry to the new '
                       'generation and restarts its revision')
    # ---- phase 09: the published camera ----------------------------------
    # graphgen leaves the interactive camera to the device backend, so the
    # snapshot publishes view_matrix[][] beside the primitives (D-029). The
    # GUI is that backend; these groups check the engine half only, and no
    # camera arithmetic is reimplemented here - every expected value is read
    # back out of the interpreter itself.
    def engine_view(peer,n,directory):
        """view_matrix[][] as the interpreter itself prints it, at %.17g.

        The engine's stdout is block buffered into the pipe, so mid-session
        transcript bytes are not a reliable read; every other stdout assertion
        in this harness is made after shutdown. One braced block redirected to
        a file gives the values now, through the interpreter's own formatting.
        """
        out=(Path(directory)/'view.txt')
        body=' '.join('printf "VM %%.17g\\n",view_matrix[%d][%d];'%(i+1,j+1)
                      for i in range(n) for j in range(n))
        command='{ '+body+' } >>> "'+out.as_posix()+'"'
        assert peer.submit(command)['payload']['outcome']=='ok'
        values=re.findall(r'VM (\S+)',out.read_text())
        assert len(values)==n*n,(len(values),n*n)
        return values

    p=Peer()
    work=tempfile.TemporaryDirectory(prefix='evolver camera ')
    snap=p.display()
    manifest=p.began()[-1]['payload']['manifest']
    n=int(manifest['view_dimension'])
    assert n==int(manifest['space_dimension'])+1,(n,manifest['space_dimension'])
    rows=manifest['view_matrix']
    assert len(rows)==n and all(len(r)==n for r in rows),rows
    assert [v for r in rows for v in r]==engine_view(p,n,work.name),(rows,)
    print('PASS the geometry manifest publishes the engine camera exactly as '
          'the interpreter prints view_matrix[][]')

    # A camera change moves the picture and nothing else: the published
    # coordinates are pre-camera, so they must not move with it. In 2.30c an
    # assignment to view_matrix[][] was an ordinary array store and the next
    # display republished the camera; 2.70a sets the redisplay flag, like
    # "set facet color", so the assignment may publish by itself.
    corners=sorted(tuple(c) for f in snap.facets for c in f.points)
    before=[v for r in rows for v in r]
    assert p.submit('view_matrix[1][1] := 2*view_matrix[1][1]')['payload']['outcome']=='ok'
    assert engine_view(p,n,work.name)!=before,'the camera did not change'
    moved=p.display()
    after_manifest=p.began()[-1]['payload']['manifest']
    after=[v for r in after_manifest['view_matrix'] for v in r]
    assert after!=before,'the republished camera is the old one'
    assert after==engine_view(p,n,work.name),(after,)
    assert sorted(tuple(c) for f in moved.facets for c in f.points)==corners, (
        'a camera change moved the published coordinates')
    print('PASS a view_matrix change republishes the camera at the next display '
          'and leaves the pre-camera coordinates untouched')

    # The published decimal strings go straight back in without a display
    # float: resubmitting them is exact on the wire.
    assign='; '.join('view_matrix[%d][%d] := %s'%(i+1,j+1,after[i*n+j])
                     for i in range(n) for j in range(n))
    assert p.submit(assign)['payload']['outcome']=='ok'
    p.display()
    again=[v for r in p.began()[-1]['payload']['manifest']['view_matrix'] for v in r]
    assert again==after,(again,after)
    p.shutdown(); work.cleanup()
    print('PASS the published camera round-trips through the interpreter '
          'exactly, so committing an unchanged camera cannot perturb it')

    # Redefined single letters (phase 11). A datafile or a command can give a
    # single letter a new meaning, so the engine publishes which letters are
    # redefined and a control bound to one can say so instead of claiming
    # built-in semantics. The quoted form always means the built-in command.
    p=Peer()
    assert p.values()['redefined_letters']==[],p.values()['redefined_letters']
    assert p.values()['counts']['facets']=='24'
    p.submit('r :::= { print 12345 }')
    assert p.values()['redefined_letters']==['r'],p.values()['redefined_letters']
    assert p.submit("'r'")['payload']['outcome']=='ok'
    assert p.values()['counts']['facets']=='96',p.values()['counts']
    assert p.submit('r')['payload']['outcome']=='ok'
    assert p.values()['counts']['facets']=='96',"bare r ran the built-in refine"
    p.submit('load "fe/cube.fe"')
    assert p.values()['redefined_letters']==[],p.values()['redefined_letters']
    assert p.values()['counts']['facets']=='24'
    p.shutdown()
    assert b'12345' in bytes(p.output[0])
    print('PASS redefined single letters are published, the quoted form keeps '
          'the built-in meaning and a reload clears the redefinition')

    # The engine's working directory (card 21ae, D-103). No command prints it
    # (`whereami` is a breakpoint stack trace), so the snapshot carries it,
    # with or without a model. chdir moves it, a failed chdir does not, and
    # a non-ASCII name works because chdir takes UTF-8 under the bridge.
    p=Peer()
    assert Path(p.query()['payload']['values']['working_directory'])==root
    with tempfile.TemporaryDirectory() as tmp:
        target=Path(tmp)/'dïr ü'; target.mkdir()
        assert p.submit('chdir "%s"'%target.as_posix())['payload']['outcome']=='ok'
        assert Path(p.values()['working_directory'])==target,p.values()['working_directory']
        assert p.submit('chdir "no/such/dir"')['payload']['outcome']=='error'
        assert Path(p.values()['working_directory'])==target
        assert p.submit('q')['payload']['boundary']=='NO_MODEL'
        assert p.values()['model_present'] is False
        assert Path(p.values()['working_directory'])==target
        p.shutdown()
    print('PASS the working directory is published with and without a model '
          'and follows chdir, including a non-ASCII directory')

    # Element pages and element identity (phase 12, D-042). A selection names
    # one typed, oriented packed ID inside one model generation and state
    # revision; the engine answers a bounded page or a bounded list of IDs and
    # never renumbers a freed slot into someone else's identity.
    p=Peer()
    total=int(p.values()['counts']['vertices'])
    page=p.page(type='vertex',offset='0',limit='4')
    assert page['type']=='vertex' and page['total']==str(total),page
    assert len(page['elements'])==4 and page['more'] is True,page
    assert [e['ordinal'] for e in page['elements']]==['1','2','3','4'],page
    assert all(e['valid'] for e in page['elements'])
    assert len(page['elements'][0]['coordinates'])==3,page['elements'][0]
    rest=p.page(type='vertex',offset=page['next_offset'],limit='200')
    assert [e['ordinal'] for e in rest['elements']]==\
        [str(k) for k in range(5,total+1)],rest
    assert rest['more'] is False,rest
    # D-196: a crowded snapshot must reserve its requested first element,
    # not emit it past v1's token ceiling after spending on metadata lists.
    # The GUI automatically requests this page after displaying vanetank.
    crowded=Peer(source='fe/vanetank.fe')
    try:
        crowded.display()
        energy=crowded.values()['total_energy']
        seen=[];offset='0'
        while True:
            batch=crowded.page(type='vertex',offset=offset,limit='200')
            assert batch['elements'],batch
            assert crowded.values()['total_energy']==energy,'inspection changed energy'
            seen.extend(e['id'] for e in batch['elements'])
            next_offset=batch['next_offset']
            if not batch['more']:break
            assert int(next_offset)>int(offset),'page made no progress'
            offset=next_offset
        assert len(seen)==8 and len(set(seen))==8,seen
        selected=crowded.page(type='vertex',ids=seen[:4])
        assert [e['id'] for e in selected['elements']]==seen[:4],selected
        for kind in ('edge','facet','body','facetedge'):
            assert crowded.page(type=kind,limit='1')['elements'],kind
        assert crowded.submit('g 10')['payload']['outcome']=='ok'
        assert crowded.submit('r')['payload']['outcome']=='ok'
        assert crowded.submit('g 10')['payload']['outcome']=='ok'
        assert crowded.page(type='vertex',limit='200')['elements']
        assert crowded.values()['counts']['facets']=='48'
        print('PASS crowded vanetank snapshots, progressing pages, four IDs, all element types and evolution')
    finally:
        crowded.shutdown()

    # Named constraint memberships make each inspected vertex substantially
    # larger than the historical estimate. Fill the metadata allowance too.
    with tempfile.TemporaryDirectory() as directory:
        fixture=Path(directory)/'crowded-constraints.fe'
        header=''.join('parameter inspection_param_%d = %d\n'%(i,i) for i in range(100))
        header+=''.join('constraint inspection_guard_%d global nonnegative\nformula: x+10 = 0\n'%i for i in range(20))
        fixture.write_text(header+(root/'fe/cube.fe').read_text())
        constrained=Peer(source=fixture)
        try:
            first=constrained.page(type='vertex',limit='1')['elements'][0]
            assert len(first['constraints'])==20,first
            assert all('name' in c for c in first['constraints'])
            selected=constrained.page(type='vertex',ids=[first['id']]*4)
            assert len(selected['elements'])==4,selected
            assert all(len(e['constraints'])==20 for e in selected['elements'])
            assert constrained.submit('g 1')['payload']['outcome']=='ok'
            print('PASS saturated metadata with large named-constraint entries and four explicit IDs')
        finally:
            constrained.shutdown()

    # FIX-226 to FIX-229: complete ID lists, wide IDs, long loops, valence.
    def every(peer,kind):
        out=[];offset='0'
        while True:
            part=peer.page(type=kind,offset=offset,limit='200'); out+=part['elements']
            if not part['more']: return out
            assert int(part['next_offset'])>int(offset),part['next_offset']
            offset=part['next_offset']
    def valences(peer):
        """The published counts, and the interpreter's own for valences_agree."""
        got={(int(e['ordinal']),int(e['valence'])) for e in every(peer,'vertex')}
        asked=peer.submit('foreach vertex vv do printf "VALENCE %d %d\\n",vv.id,vv.valence')
        assert asked['payload']['outcome']=='ok'
        return got
    def valences_agree(peer,got):
        # The engine's stdout is complete only after it ends.
        want={(int(a),int(b)) for a,b in re.findall(r'(?m)^VALENCE (\d+) (\d+)\s*$',bytes(peer.output[0]).decode('latin-1'))}
        assert got==want and len(want)>3,(sorted(got)[:9],sorted(want)[:9])
    ids_peer=Peer()
    try:
        assert ids_peer.submit('g 1; r')['payload']['outcome']=='ok'
        ids=[e['id'] for e in every(ids_peer,'edge')][:64]; assert len(ids)==64
        answered=[];parts=0
        while len(answered)<64:
            part=ids_peer.page(type='edge',ids=ids[len(answered):]); got=[e['id'] for e in part['elements']]
            left=64-len(answered)-len(got); parts+=1
            assert got and part['more'] is (left>0),(len(got),left,part['more'])
            assert part['listed']==str(len(got)) and part['next_offset']==(str(len(got)) if left else '0'),part
            answered+=got
        assert answered==ids and parts>1,parts
        width=int(ids_peer.values()['capabilities']['element_id_bits'])
        if width<64:
            for wide in (int(ids[0])+2**32,2**63+int(ids[0])):
                refusal=ids_peer.ask({'type':'edge','ids':[ids[1],str(wide)]})
                assert refusal['message_type']=='protocol_error' and refusal['payload']['fatal'] is False,refusal
                assert refusal['payload']['code']=='query_state_element_request_unsupported'
        assert ids_peer.page(type='edge',ids=[ids[0]])['elements'][0]['valid'] is True
        film=valences(ids_peer)
        body=ids_peer.page(type='body',limit='1')['elements'][0]['id']
        assert ids_peer.page(type='body',ids=[str(int(body)+1)])['elements'][0]['out_of_range'] is True
    finally:
        ids_peer.shutdown()
    valences_agree(ids_peer,film)
    print('PASS 64 edge IDs in %d declared parts, wide IDs refused, film valence'%parts)
    simplex=Peer(source='fe/simplex3.fe')
    try:
        assert {e['valence'] for e in every(simplex,'vertex')}=={'4'}
        assert simplex.submit('g 1')['payload']['outcome']=='ok'
        cells=valences(simplex)
        page3=simplex.page(type='facet',limit='1')
        assert page3['surface_dimension']=='3' and page3['representation']=='simplex',page3
    finally:
        simplex.shutdown()
    valences_agree(simplex,cells)
    print('PASS simplex vertex valence counts facets')
    with tempfile.TemporaryDirectory() as directory:
        def loop_model(n,reverse=(),open_arc=False,swap=None):
            """n vertices on a circle; edge k runs from k to k+1, or back."""
            corners=list(range(1,n+1))
            if swap: corners[swap-1]=n+1
            ends=[(corners[i],corners[(i+1)%n]) for i in range(n-1 if open_arc else n)]
            text='string\nspace_dimension 2\nvertices\n'
            text+=''.join('%d %.17g %.17g\n'%(i+1,math.cos(2*math.pi*i/n),math.sin(2*math.pi*i/n)) for i in range(n))
            text+='%d 2 2\nedges\n'%(n+1)
            text+=''.join('%d %d %d\n'%((i+1,b,a) if i+1 in reverse else (i+1,a,b)) for i,(a,b) in enumerate(ends))
            loop=[-(i+1) if i+1 in reverse else i+1 for i in range(len(ends))]
            text+='faces\n1 '+' '.join(map(str,loop))+'\n'
            path=Path(directory)/'loop.fe'; path.write_text(text); return path,corners,loop
        def facet_entry(**options):
            path,corners,loop=loop_model(**options); peer=Peer(source=path)
            try:
                part=peer.page(type='facet',limit='1'); assert len(part['elements'])==1,part
                assert part['representation']=='string' and part['surface_dimension']=='1',part
                again=peer.page(type='facet',ids=[part['elements'][0]['id']])['elements'][0]
                assert again==part['elements'][0]
                got=valences(peer) if options['n']==13 else None
            finally: peer.shutdown()
            if got: valences_agree(peer,got)
            return again,corners,loop
        entry,corners,loop=facet_entry(n=12)
        assert len(entry['corners'])==12 and 'corner_count' not in entry,entry
        digests=set()
        for options in (dict(n=13,reverse=(2,13)),dict(n=13),dict(n=13,swap=13),dict(n=500,reverse=(400,))):
            entry,corners,loop=facet_entry(**options)
            assert entry['corners_complete'] is True and entry['corners_open'] is False,entry
            assert [int(x) for x in entry['corner_vertices'].split()]==corners,options
            assert [int(x) for x in entry['corner_edges'].split()]==loop,options
            assert entry['corner_count']==str(len(loop)) and len(entry['corners'])==12
            digests.add(entry['corner_digest'])
        assert len(digests)==4,digests
        entry,corners,loop=facet_entry(n=6,open_arc=True)
        assert entry['corners_open'] is True and [int(x) for x in entry['corner_vertices'].split()]==corners,entry
        assert [int(x) for x in entry['corner_edges'].split()]==loop and len(entry['corners'])==5,entry
        entry,corners,loop=facet_entry(n=6000)
        assert entry['corners_complete'] is False and entry['corner_count']=='6000' and 'corner_edges' not in entry,entry
        print('PASS string loops of 12, 13, 500 and 6000 edges, an open one, and their valence')

    # The user-facing index is the ordinal, and it is exactly what vertex[k]
    # and the .id attribute mean, so a page entry addresses the same element
    # the command language does.
    first=page['elements'][0]
    k=first['ordinal']
    idcheck=('printf "IDCHECK %d %.17g\\n",vertex['+k+'].id,vertex['+k+'].x')
    assert p.submit(idcheck)['payload']['outcome']=='ok'
    want=('IDCHECK '+k+' '+first['coordinates'][0]).encode()
    # An explicit ID list answers every ID, including one that no longer
    # exists, so a stale selection learns it is gone rather than silently
    # landing on the element that took over the slot.
    ids=[e['id'] for e in page['elements']]
    byid=p.page(type='vertex',ids=ids)
    assert byid['by_id'] is True and len(byid['elements'])==4,byid
    assert [e['id'] for e in byid['elements']]==ids,byid
    facets=p.page(type='facet',offset='0',limit='3')
    assert len(facets['elements'][0]['corners'])==3,facets['elements'][0]
    edges=p.page(type='edge',offset='0',limit='2')
    assert edges['elements'][0]['tail']['ordinal'],edges
    bodies=p.page(type='body',offset='0',limit='4')
    assert bodies['total']=='1' and bodies['elements'][0]['fixed_volume'],bodies
    # Deletion frees a slot. The freed ID is reported invalid, and the page
    # skips it instead of shifting the elements after it onto its ordinal.
    before=p.page(type='edge',offset='0',limit='200')
    victim=before['elements'][1]
    assert p.submit('delete edge[%s]'%victim['ordinal'])['payload']['outcome']=='ok'
    gone=p.page(type='edge',ids=[victim['id']])
    assert gone['elements'][0]['valid'] is False,gone
    after=p.page(type='edge',offset='0',limit='200')
    assert victim['ordinal'] not in [e['ordinal'] for e in after['elements']],after
    # An ordinary boundary snapshot carries no element page: a page is only
    # ever the answer to the query that asked for one.
    p.submit('')
    assert 'element_page' not in p.values(),p.values().keys()
    # Requests the engine will not serve are refused recoverably and the
    # session keeps working.
    for bad in ({'type':'quantity'},{'type':'vertex','limit':'0'},
                {'type':'vertex','limit':'201'},{'type':'vertex','ids':[]}):
        refusal=p.ask(bad)
        assert refusal['message_type']=='protocol_error',bad
        assert refusal['payload']['code']=='query_state_element_request_unsupported'
        assert refusal['payload']['fatal'] is False
    assert p.page(type='vertex',limit='1')['elements'],'session still serves queries'
    # A reload starts a new generation; a page from the old one is refused,
    # so a selection cannot be carried silently across a model replacement.
    stale=p.generation
    p.submit('load "fe/cube.fe"')
    assert p.generation==stale+1,(p.generation,stale)
    p.request+=1
    p.send('query_state',{'elements':{'type':'vertex'}},
           request_id=str(p.request),model_generation=str(stale))
    refusal=p.until('protocol_error')
    assert refusal['payload']['code']=='query_state_stale_request',refusal
    assert p.page(type='vertex',limit='200')['total']==str(total)
    p.shutdown()
    # The engine's stdout is block buffered, so it is read after exit: the
    # ordinal a page publishes is the one `vertex[k].id` reports, and the
    # coordinate it publishes is the one `vertex[k].x` prints.
    assert want in bytes(p.output[0]),bytes(p.output[0])[-400:]
    print('PASS element pages answer by page and by ID, a freed slot is '
          'reported invalid and never renumbered, an unsupported request is '
          'refused recoverably and a stale generation cannot be paged')

    # First-order solver settings (phase 13, D-045). The engine publishes the
    # settings iterate.c actually reads, as an optional additive v1 field, and
    # publishing them recalculates nothing.
    p=Peer()
    solver=p.values()['solver']
    assert solver['scale_mode']=='optimizing',solver
    assert solver['conjugate_gradient'] is False,solver
    assert solver['ribiere'] is True,solver
    assert solver['check_increase'] is False,solver
    assert solver['total_time']=='0',solver
    # Every published field is the interpreter's own value for the same name.
    names=[('scale','scale'),('scale_limit','scale_limit'),
           ('scale_scale','scale_scale'),('total_time','total_time')]
    def reconcile(tag):
        got=p.values()['solver']
        fmt=' '.join('%.17g' for _ in names)
        expr=','.join(name for _,name in names)
        assert p.submit('printf "SOLVER%s %s\\n",%s'%(tag,fmt,expr)
                        )['payload']['outcome']=='ok'
        return ('SOLVER%s '%tag+' '.join(got[key] for key,_ in names)).encode()
    wants=[reconcile('A')]
    # Scale value, scale mode, optimizing bound, over-relaxation and both
    # conjugate gradient toggles each move exactly the field they name.
    # `set scale` sets the value and leaves the mode alone; `optimize off`
    # fixes the mode at whatever value the scale then holds.
    assert p.submit('set scale 0.05')['payload']['outcome']=='ok'
    solver=p.values()['solver']
    assert solver['scale']=='0.050000000000000003',solver
    assert solver['scale_mode']=='optimizing','set scale changed the scale mode'
    assert p.submit('optimize off')['payload']['outcome']=='ok'
    solver=p.values()['solver']
    assert solver['scale_mode']=='fixed',solver
    assert solver['scale']=='0.050000000000000003','optimize off moved the scale'
    assert p.submit('optimize 0.3')['payload']['outcome']=='ok'
    solver=p.values()['solver']
    assert solver['scale_mode']=='optimizing',solver
    assert solver['scale_limit']=='0.29999999999999999',solver
    assert p.submit('scale_scale := 0.9')['payload']['outcome']=='ok'
    assert p.values()['solver']['scale_scale']=='0.90000000000000002',p.values()['solver']
    assert p.submit('conj_grad on')['payload']['outcome']=='ok'
    assert p.values()['solver']['conjugate_gradient'] is True
    assert p.submit('ribiere off')['payload']['outcome']=='ok'
    assert p.values()['solver']['ribiere'] is False
    assert p.submit('check_increase on')['payload']['outcome']=='ok'
    assert p.values()['solver']['check_increase'] is True
    wants.append(reconcile('B'))
    # A query answers with the same settings and moves no revision: reading
    # solver state cannot change solver state.
    before=p.query()
    after=p.query()
    assert before['payload']['values']['solver']==after['payload']['values']['solver']
    assert before['state_revision']==after['state_revision'],(before,after)
    assert after['payload']['values']['solver']==p.values()['solver']
    p.shutdown()
    out=bytes(p.output[0])
    for want in wants: assert want in out,(want,out[-400:])
    print('PASS first-order solver settings are published, each command moves '
          'only the field it names, the values equal the interpreter\'s own '
          'print and a query changes neither them nor the revision')

    # A convergence threshold is an ordinary interpreter loop, so it cannot
    # change a solver setting, and it reaches exactly where the same number of
    # plain iterations reaches.
    p=Peer()
    settings=p.values()['solver']
    loop=('{ gui_converge_previous := 0; gui_converge_steps := 0; '
          'do { gui_converge_previous := total_energy; g; '
          'gui_converge_steps := gui_converge_steps + 1 } '
          'while (gui_converge_steps < 200 and '
          'abs(gui_converge_previous - total_energy) > 1e-8 and breakflag == 0) }')
    assert p.submit(loop)['payload']['outcome']=='ok'
    converged=p.values()['total_energy']
    solver=p.values()['solver']
    for key in ('scale_mode','scale_limit','scale_scale','conjugate_gradient',
                'ribiere','check_increase'):
        assert solver[key]==settings[key],(key,solver[key],settings[key])
    steps=[g for g in p.values()['parameters'] if g['name']=='gui_converge_steps']
    assert steps and steps[0]['value']=='4',steps
    p.shutdown()
    q=Peer()
    assert q.submit('g 4')['payload']['outcome']=='ok'
    assert q.values()['total_energy']==converged,(q.values()['total_energy'],converged)
    q.shutdown()
    print('PASS an interpreter convergence loop stops on its own threshold, '
          'leaves every solver setting as it was, and reaches exactly the '
          'energy the same count of plain iterations reaches')

    # Mesh operation counters (phase 14, D-049). The engine publishes its own
    # counters as an optional additive v1 field; reading them computes nothing
    # and a query repeats them without moving the revision.
    p=Peer()
    mesh=p.values()['mesh_counts']
    for key in ('equiangulations','edge_refines','facet_refines','edge_deletes',
                'facet_deletes','vertex_pops','edge_pops','edgeswaps',
                't1_edgeswaps','pop_tri_to_edge','pop_edge_to_tri',
                'pop_quad_to_quad','vertex_dissolves','edge_dissolves',
                'facet_dissolves','body_dissolves','notches'):
        assert key in mesh,(key,mesh)
        assert mesh[key]=='0',(key,mesh)
    # A scoped refinement moves the counter the engine keeps for it, and the
    # published number is the interpreter's own variable of the same name.
    assert p.submit('refine edge[1]')['payload']['outcome']=='ok'
    mesh=p.values()['mesh_counts']
    assert mesh['edge_refines']!='0',mesh
    assert p.submit('printf "MESHA %d %d %d\\n",edge_refine_count,'
                    'equi_count,edge_delete_count')['payload']['outcome']=='ok'
    wants=[('MESHA %s %s %s'%(mesh['edge_refines'],mesh['equiangulations'],
                              mesh['edge_deletes'])).encode()]
    # An equiangulation changes no element count at all, so the counter is the
    # only published evidence that anything happened.
    counts=p.values()['counts']
    assert p.submit('equiangulate edges')['payload']['outcome']=='ok'
    assert p.values()['counts']==counts,'equiangulation changed an element count'
    mesh=p.values()['mesh_counts']
    assert p.submit('printf "MESHB %d\\n",equi_count')['payload']['outcome']=='ok'
    wants.append(('MESHB %s'%mesh['equiangulations']).encode())
    # Reading is not an operation.
    before=p.query()
    after=p.query()
    assert before['payload']['values']['mesh_counts']== \
           after['payload']['values']['mesh_counts']
    assert before['state_revision']==after['state_revision'],(before,after)
    p.shutdown()
    out=bytes(p.output[0])
    for want in wants: assert want in out,(want,out[-400:])
    print('PASS mesh operation counters are published, move only for the '
          'operation that keeps them, equal the interpreter\'s own variables '
          'and are unchanged by a query')

    # Declared constraints and parametric boundaries (phase 15, D-051). The
    # engine publishes the model's own declarations as an optional additive v1
    # field, read where dump.c reads them; a formula is source text printed by
    # the interpreter's own printer, never a value computed at a coordinate.
    p=Peer(source='fe/mound.fe')
    v=p.values()
    assert v['capabilities']['constraints'] is True,v['capabilities']
    assert v['capabilities']['boundaries'] is False,v['capabilities']
    assert v['capabilities']['parameters'] is True,v['capabilities']
    assert v['counts']['constraints']=='1',v['counts']
    assert v['counts']['boundaries']=='0',v['counts']
    con=v['constraints']
    assert len(con)==1 and con[0]['number']=='1',con
    assert con[0]['formula'],con
    # The declaration published is the one `list constraint` prints.
    assert p.submit('list constraint 1')['payload']['outcome']=='ok'
    wants=[con[0]['formula'].encode()]
    # A body's volume constraint, and the engine's own rule that a prescribed
    # pressure unfixes the volume.
    body=v['bodies'][0]
    assert body['fixed_volume'] is True and body['prescribed_pressure'] is False,body
    assert p.submit('set body[1] target 2')['payload']['outcome']=='ok'
    assert p.values()['bodies'][0]['target_volume']=='2',p.values()['bodies']
    assert p.submit('set body[1] pressure 1')['payload']['outcome']=='ok'
    body=p.values()['bodies'][0]
    assert body['prescribed_pressure'] is True and body['fixed_volume'] is False,body
    # Reading declarations is not an operation.
    before=p.query(); after=p.query()
    assert before['payload']['values']['constraints']==            after['payload']['values']['constraints']
    assert before['state_revision']==after['state_revision'],(before,after)
    p.shutdown()
    out=bytes(p.output[0])
    for want in wants: assert want in out,(want,out[-400:])
    print('PASS declared constraints are published as the interpreter prints '
          "them, body volume and pressure follow the engine's own rule, and "
          'reading a declaration is not an operation')

    # content_rank holds only digits in v1, so a negative rank has its own field.
    with tempfile.TemporaryDirectory() as directory:
        fixture=Path(directory)/'rank.fe'
        ranks=(-7,0,3,-2000000000)
        fixture.write_text(''.join(f'constraint {n} content_rank {r}\nformula: z = {n}\n' for n,r in enumerate(ranks,1))+
            'boundary 1 parameters 1 content_rank -2\nx1: p1\nx2: 0\nx3: 0\n'
            'vertices\n1 0 0 1 constraint 1\n2 1 0 1\nedges\n1 1 2\n')
        p=Peer(source=str(fixture))
        v=p.values()
        got=[(c['content_rank'],c.get('content_rank_signed')) for c in v['constraints']+v['boundaries']]
        assert got==[('0','-7'),('0',None),('3',None),('0','-2000000000'),('0','-2')],got
        p.shutdown()
    print('PASS a negative content rank is published as declared')

    # Parametric boundaries, their coordinate functions, and the boundary
    # parameters a vertex on one is actually stored as.
    p=Peer(source='fe/cat.fe')
    v=p.values()
    assert v['capabilities']['boundaries'] is True,v['capabilities']
    assert v['capabilities']['constraints'] is False,v['capabilities']
    assert v['counts']['boundaries']=='2',v['counts']
    bdry=v['boundaries'][0]
    assert bdry['parameters']=='1',bdry
    formulas=[c['formula'] for c in bdry['coordinates']]
    assert len(formulas)==3 and 'cos' in formulas[0] and 'sin' in formulas[1],formulas
    vertex=p.page(type='vertex',offset='0',limit='1')['elements'][0]
    assert 'boundary_parameters' in vertex,vertex
    assert vertex['boundary']=='1',vertex
    assert len(vertex['boundary_parameters'])==1,vertex
    # Setting the parameter moves the vertex through the boundary's own
    # coordinate functions; the engine is the only evaluator of them.
    assert p.submit('vertex[1].p1 := 0.5')['payload']['outcome']=='ok'
    moved=p.page(type='vertex',ids=[vertex['id']])['elements'][0]
    assert moved['boundary_parameters'][0].startswith('0.5'),moved
    rmax=float([g for g in p.values()['parameters'] if g['name']=='RMAX'][0]['value'])
    import math
    x1,x2,x3=[float(c) for c in moved['coordinates']]
    assert abs(x1-rmax*math.cos(0.5))<=1e-12*abs(rmax),(x1,rmax)
    assert abs(x2-rmax*math.sin(0.5))<=1e-12*abs(rmax),(x2,rmax)
    assert abs(x3-1.0)<=1e-12,x3
    p.shutdown()
    print('PASS parametric boundaries publish their coordinate functions, and '
          'a vertex on one is positioned by its published boundary parameters')

    # ---- phase 17: display state and the v2 facet record -------------------
    p=Peer()
    v=p.values()
    d=v['display']
    for key in ('clip_view','slice_view','clip_coeff','slice_coeff',
                'torus_display_mode','transforms','transform_count',
                'transform_depth','transform_expr','edges_shown',
                'hidden_surface','facet_colors','shading','backcull',
                'interp_normals','thickness','labels','view_4d','smooth_graph',
                'bezier_basis','circular_arc_draw','string_curve_tolerance'):
        assert key in d,(key,sorted(d))
    assert len(d['clip_coeff'])==10,len(d['clip_coeff'])
    assert all(len(row)==len(d['slice_coeff']) for row in d['clip_coeff'])
    # Publishing display state runs no graphics and moves no revision.
    before=p.snapshot()['state_revision']
    assert p.query()['payload']['values']['display']==d
    assert p.query()['state_revision']==before
    # The packing a client needs to name an element the way ELNAME does.
    caps=v['capabilities']
    for key in ('element_id_offset_bits','element_id_sign_bit',
                'element_id_valid_bit','element_id_type_shift'):
        assert key in caps,(key,sorted(caps))
    offset=int(caps['element_id_offset_bits']); valid=int(caps['element_id_valid_bit'])
    assert 0<offset<valid<int(caps['element_id_bits'])
    # Each setting the GUI sends is an existing spelling and lands where the
    # engine keeps it.
    assert p.submit('clip_coeff[1][1] := 1')['payload']['outcome']=='ok'
    assert p.submit('clip_coeff[1][4] := 0.5')['payload']['outcome']=='ok'
    assert p.submit('clip_view on')['payload']['outcome']=='ok'
    d=p.values()['display']
    assert d['clip_view'] is True,d['clip_view']
    assert d['clip_coeff'][0][0]=='1' and d['clip_coeff'][0][3]=='0.5',d['clip_coeff'][0]
    snap=p.display()
    manifest=p.began()[-1]['payload']['manifest']
    assert 'clip_view' in manifest['transforms_applied'],manifest
    # The engine clipped once: nothing is published on the far side.
    assert all(c[0]<=0.5+1e-9 for f in snap.facets for c in f.points)
    assert p.submit('clip_view off')['payload']['outcome']=='ok'
    # show_trans is the graphics key processor reached from the main prompt,
    # so the flag the GUI shows is the flag the engine flipped.
    assert p.submit('show_expr facets where id == 1')['payload']['outcome']=='ok'
    snap=p.display()
    # Preserve the original unsigned protocol sentinel across the upgrade.
    assert any(f.color == 0xfffffffe and f.backcolor == 0xfffffffe for f in snap.facets)
    assert all(f.color != 0xfffffffd and f.backcolor != 0xfffffffd for f in snap.facets)
    assert p.submit('show_expr facets')['payload']['outcome']=='ok'
    was=p.values()['display']['edges_shown']
    assert p.submit('show_trans "e"')['payload']['outcome']=='ok'
    assert p.values()['display']['edges_shown'] is not was
    assert p.submit('show_trans "e"')['payload']['outcome']=='ok'
    assert p.values()['display']['edges_shown'] is was
    assert p.values()['display']['labels']=='unset'
    assert p.submit('labelflag on')['payload']['outcome']=='ok'
    assert p.values()['display']['labels']=='id'
    p.shutdown()
    print('PASS display state is published inertly, its settings land where the '
          'engine keeps them, and the engine applies clipping exactly once')

    # Every wireframe segment inside a facet record names its source edge, so a
    # soapfilm model's edges have a display identity without a second geometry
    # route.
    p=Peer()
    snap=p.display()
    begin=p.began()[-1]['payload']
    assert begin['encoding']=='evolver-primitives-v2',begin['encoding']
    assert begin['manifest']['facet_record_bytes']=='240'
    assert len(snap.edges)==0 and len(snap.facets)>0
    corner_edges={e for f in snap.facets for e in f.edge_ids}
    assert all(corner_edges),'a facet corner carried no source edge ID'
    mask=(1<<int(p.values()['capabilities']['element_id_offset_bits']))-1
    ordinals={(e&mask)+1 for e in corner_edges}
    total=int(p.values()['counts']['edges'])
    assert ordinals=={n for n in range(1,total+1)},(len(ordinals),total)
    p.shutdown()
    print('PASS every facet-record wireframe segment names its source edge, '
          'covering exactly the engine\'s own edge ordinals')

    # Source assistance (phase 18) is engine metadata, never a second parser:
    # a procedure declared at the prompt is published from the interpreter's
    # own symbol table with its argument names and types.
    p=Peer()
    assert 'phase18_set' not in {s['name'] for s in p.values()['symbols']}
    assert p.submit('procedure phase18_set(real amount) { print amount }'
                    )['payload']['outcome']=='ok'
    symbols=p.values()['symbols']
    assert len(symbols)==int(p.values()['symbols_listed']),len(symbols)
    assert symbols,'no symbols published'
    found=[s for s in symbols if s['name']=='phase18_set']
    assert len(found)==1,found
    declared=found[0]
    assert declared['permanent'] is False,declared
    assert declared['kind']=='procedure',declared
    assert declared['arg_count']=='1',declared
    assert [(a['name'],a['type']) for a in declared['arguments']]==[
        ('amount','real')],declared
    # A diagnostic raised inside a nested command file names that file and the
    # interpreter's own line number, captured before kb_error() unwinds the
    # source stack.
    with tempfile.TemporaryDirectory() as tmp:
        inner=Path(tmp)/'inner18.cmd'; outer=Path(tmp)/'outer18.cmd'
        nl=chr(10)
        inner.write_text(nl.join(['// retained first line','phase18_value := ;','']))
        outer.write_text('read "%s"'%inner.as_posix()+nl)
        p.submit('read "%s"'%outer.as_posix())
        diagnostics=[e for e in p.seen if e['message_type']=='diagnostic']
    located=[e['payload'] for e in diagnostics
             if e['payload'].get('source_file','').endswith('inner18.cmd')]
    assert located,[e['payload'] for e in diagnostics]
    assert located[0]['line']=='2',located[0]
    assert located[0]['source_kind']=='command_file',located[0]
    assert located[0]['severity']=='error',located[0]
    # The engine recovered: the session is still usable at the same boundary.
    assert p.submit('print 1')['payload']['outcome']=='ok'
    p.shutdown()
    print('PASS callable metadata comes from the interpreter symbol table and '
          'a nested source diagnostic names its own file and line')

    # 21af: both logging flags are authoritative, including failed fopen.
    p=Peer()
    assert p.values()['session_logs']=={
        'transcript': {'active': False, 'path': ''},
        'keystrokes': {'active': False, 'path': ''}, 'legacy_commands_active': False}
    caps=p.values()['capabilities']
    assert caps['permload'] is False and '3364' in caps['permload_reason']
    with tempfile.TemporaryDirectory() as tmp:
        for kind,verb in [('transcript','logfile'),('keystrokes','keylogfile')]:
            name=(Path(tmp)/(kind+' '+chr(233)+'.log')).as_posix()
            p.submit('%s "%s"'%(verb,name))
            assert p.values()['session_logs'][kind]=={'active':True,'path':name}
            p.submit(verb+' off')
            assert p.values()['session_logs'][kind]=={'active':False,'path':name}
            result=p.submit('%s "%s"'%(verb,(Path(tmp)/'missing'/'fail.log').as_posix()))
            assert result['payload']['outcome']=='ok'
            assert not p.values()['session_logs'][kind]['active']
    p.submit('quit')
    assert not p.values()['model_present']
    assert not p.values()['session_logs']['legacy_commands_active']
    assert not any(p.values()['session_logs'][kind]['active'] for kind in ('transcript','keystrokes'))
    p.shutdown()
    print('PASS session logging flags and remembered UTF-8 names follow owner state, '
          'including failed opens and NO_MODEL')

    # 21ag: owner-thread system status is independent of command outcome.
    p=Peer()
    assert 'last_system_status' not in p.values()
    caps=p.values()['capabilities']
    for key in ('external_shell','geomview_transport'):
        assert caps[key] is False and caps[key+'_reason']
    line='cmd /c "exit /b 7"' if os.name=='nt' else "sh -c 'exit 7'"
    command='system "'+line.replace('"','\\"')+'"'
    assert p.submit(command)['payload']['outcome']=='ok'
    assert p.values()['last_system_status']==(7 if os.name=='nt' else 7*256)
    p.submit('quit')
    assert p.values()['last_system_status']==(7 if os.name=='nt' else 7*256)
    assert p.values()['capabilities']['external_shell'] is False
    p.shutdown()
    print('PASS external CRT status and unavailable shell/Geomview capabilities at owner boundaries')

    # 21ah1: inert owner publication, bounded whole strings and model lifetime.
    p=Peer()
    initial=p.values()
    assert initial['display']['texts']==[]
    assert initial['display']['text_id_limit']=='100'
    assert initial['capabilities']['display_colormap'] is False
    assert 'palette' in initial['capabilities']['display_colormap_reason']
    assert p.submit('caption_id := display_text(0.125,0.75,0.0625,"Caf'+chr(233)+'\\nline")')['payload']['outcome']=='ok'
    display=p.values()['display']
    assert display['texts']==[{'id':'1','x':'0.125','y':'0.75','size':'0.0625','text':'Caf'+chr(233)+'\nline'}],display
    assert display['text_count']=='1' and display['texts_truncated'] is False
    before=p.snapshot()
    after=p.query()
    assert after['state_revision']==before['state_revision']
    assert after['payload']['values']['display']==display
    assert not p.began(), 'query must not generate geometry'
    for invalid in (0,101,-1):
        assert p.submit('delete_text(%d)'%invalid)['payload']['outcome']=='error'
        assert any(e['message_type']=='diagnostic' and e['payload']['code']=='7543' for e in p.seen)
        assert p.values()['display']['texts']==display['texts']
    assert p.submit('large_id := display_text(0.1,0.1,0.04,"'+('x'*8000)+'")')['payload']['outcome']=='ok'
    assert p.values()['display']['texts_truncated'] is True
    assert p.values()['display']['texts']==display['texts']
    assert p.values()['display']['text_count']=='2'
    assert p.values()['detail_truncated'] is True
    assert p.submit('delete_text(large_id)')['payload']['outcome']=='ok'
    assert p.values()['display']['texts_truncated'] is False
    assert p.submit('delete_text(caption_id)')['payload']['outcome']=='ok'
    assert p.values()['display']['texts']==[]
    assert p.submit('caption_id := display_text(0.125,0.75,0.0625,"fresh")')['payload']['outcome']=='ok'
    assert p.values()['display']['texts'][0]['id']=='1'
    generation=p.snapshot()['model_generation']
    assert p.submit('load "fe/cube.fe"')['payload']['outcome']=='ok'
    assert p.snapshot()['model_generation']!=generation
    assert p.values()['display']['texts']==[] and p.values()['display']['text_count']=='0'
    assert p.values()['total_energy']==initial['total_energy']
    p.submit('quit')
    assert 'display' not in p.values()
    p.shutdown()
    print('PASS positioned text owner values, UTF-8, inert queries, invalid-ID recovery, whole-entry budget and reload lifetime')

    # 21ah2/21ai: backend semantics and current camera without redisplay.
    p=Peer(source='fe/twointor.fe')
    initial=p.values()
    d=initial['display']; caps=initial['capabilities']
    assert caps['close_native_display'] is False and 'null' in caps['close_native_display_reason']
    assert caps['transform_parity_array'] is False and '2381' in caps['transform_parity_array_reason']
    assert d['periods_available'] and not d['periods_truncated']
    for name in ('torus_periods','inverse_periods'):
        assert len(d[name])==3 and all(len(row)==3 for row in d[name])
    for word in ('close_show','show_off'):
        assert p.submit(word)['payload']['outcome']=='ok'
        assert p.values()['display']==d and not p.began()
    assert p.submit('print view_transform_parity[1]')['payload']['outcome']=='error'
    assert p.values()['display']==d
    assert p.submit('print torus_periods[0][1]')['payload']['outcome']=='error'
    assert p.values()['display']==d
    assert p.submit('load "fe/cube.fe"')['payload']['outcome']=='ok'
    assert not p.values()['display']['periods_available']
    assert 'torus_periods' not in p.values()['display']
    assert p.submit('autodisplay off')['payload']['outcome']=='ok'
    before=p.values()['display']['view_matrix']
    assert p.submit('show_trans "r"')['payload']['outcome']=='ok'
    after=p.values()['display']['view_matrix']
    assert before!=after and not p.began()
    revision=p.snapshot()['state_revision']
    q=p.query()
    assert q['state_revision']==revision and q['payload']['values']['display']['view_matrix']==after
    p.submit('quit')
    assert 'display' not in p.values()
    p.shutdown()
    print('PASS backend close no-ops, unavailable parity, periodic arrays and current camera without redisplay')

    # 21ak: owner reads preserve automatic settings, including refinement changes.
    p=Peer()
    for word in ('autopop','autopop_quartic','autochop','immediate_autopop','star_finagling','force_deletion','pop_disjoin','pop_enjoin','pop_to_edge','pop_to_face','kraynikpopvertex','kraynikpopedge'):
        for state in ('on','off'):
            assert p.submit(word+' '+state)['payload']['outcome']=='ok'
            assert p.values()['topology_settings'][word] is (state=='on')
    for left,right in (('pop_disjoin','pop_enjoin'),('pop_to_edge','pop_to_face')):
        for word,other in ((left,right),(right,left),(left,right)):
            assert p.submit(word+' on')['payload']['outcome']=='ok'
            settings=p.values()['topology_settings']
            assert settings[word] is True and settings[other] is False
        p.submit(left+' off')
    assert p.submit('autochop := 0.6/2')['payload']['outcome']=='ok'
    assert p.values()['topology_settings']['autochop_length']=='0.29999999999999999'
    assert p.values()['topology_settings']['autochop'] is False
    assert p.submit('r')['payload']['outcome']=='ok'
    settings=p.values()['topology_settings']
    assert settings['autochop_length']=='0.14999999999999999'
    before=p.snapshot()
    after=p.query()
    assert before['state_revision']==after['state_revision']
    assert after['payload']['values']['topology_settings']==settings
    p.submit('quit')
    assert 'topology_settings' not in p.values()
    p.shutdown()
    print('PASS automatic topology owner flags, independent length, refinement and inert queries')

    # D-257: engine preconditions published for the Hessian family.
    p=Peer()
    so=p.values()['second_order']
    assert so['pressures_valid'] is False,so
    assert so['finite_difference_allowed'] is False,so
    assert so['special_normal_vector_set'] is False,so
    # D-285: no solve result before a solve; a user name takes the word.
    assert so['solve_name_taken'] is False and 'solve_status' not in so and 'solve_steps' not in so,so
    assert p.submit('hessian')['payload']['outcome']!='ok'
    caps=p.values()['capabilities']
    assert caps['reorder_storage'] is False and 'vertex_order_key' in caps['reorder_storage_reason'],caps
    assert p.submit('g 1')['payload']['outcome']=='ok'
    assert p.values()['second_order']['pressures_valid'] is True
    assert p.values()['second_order']['finite_difference_allowed'] is False
    assert p.submit('hessian')['payload']['outcome']=='ok'
    for kind in ('vertex','edge','facet','body'):
        assert p.submit('define %s attribute %s_order_key real'%(kind,kind))['payload']['outcome']=='ok'
    caps=p.values()['capabilities']
    assert p.submit('solve')['payload']['outcome']=='ok'
    so=p.values()['second_order']
    assert so['solve_status']=='0' and int(so['solve_steps'])>0 and float(so['solve_decrement'])>=0,so
    assert p.submit('solve 0')['payload']['outcome']=='ok'
    so=p.values()['second_order']
    assert so['solve_status']=='2' and so['solve_steps']=='0',so
    assert p.submit('solve := { g 1 }')['payload']['outcome']=='ok'
    assert p.values()['second_order']['solve_name_taken'] is True
    assert caps['reorder_storage'] is False and 'facetedge_order_key' in caps['reorder_storage_reason'],caps
    assert p.submit('define facetedge attribute facetedge_order_key real')['payload']['outcome']=='ok'
    assert p.values()['capabilities']['reorder_storage'] is True
    assert 'reorder_storage_reason' not in p.values()['capabilities']
    assert p.submit('reorder_storage')['payload']['outcome']=='ok'
    p.shutdown()
    print('PASS D-257 Hessian, hessian_diff, special normal and reorder_storage preconditions')

    # D-301: over a raised ceiling the surface arrives whole from fewer
    # vertices, and with every facet inside the region the client asks for.
    client_fixture.GEOMETRY_MAX=17*1024*1024
    try:
        p=Peer(mib=17); p.c.settimeout(30)
        def odd(scene):
            uses=collections.Counter()
            for f in scene.facets:
                ids=[pt_id for pt_id in f.vertex_ids]
                for i in range(3): uses[frozenset((ids[i],ids[(i+1)%3]))]+=1
            return sum(n%2 for n in uses.values())
        whole=p.display('r 4; showq')
        assert 'simplified' not in p.began()[-1]['payload']['manifest'] and len(whole.facets)==6144
        merged=p.display('r 2; showq')
        manifest=p.began()[-1]['payload']['manifest'];simple=manifest['simplified']
        assert simple['source_facet_count']=='98304' and not manifest['truncated'],simple
        assert simple['region_exact'] is False and simple['region']==[],simple
        assert len(p.d.visible)<=17*1024*1024 and merged.flags&geometry_fixture.F_SIMPLIFIED
        assert 30000<len(merged.facets)<98304 and odd(merged)==0,(len(merged.facets),odd(merged))
        values=p.values()
        corner=p.region([['1','0','0','0.1']]);simple=corner['simplified'];scene=p.geometry()
        assert simple['region_exact'] is True and len(simple['region'])==1,simple
        assert odd(scene)==0,'the seam between detail and the rest has holes'
        ids={f.facet_id for f in scene.facets if all(pt[0]<=0.1 for pt in f.points)}
        assert len(ids)>3000,len(ids)
        assert p.values()['total_energy']==values['total_energy'] and p.values()['counts']==values['counts']
        for bad in ([['1','0','0']],[['1','0','0','x']],[['1','0','0','1']]*7,'all'):
            assert p.region(bad)['payload']['code']=='query_state_geometry_region_unsupported',bad
        assert p.region([])['simplified']['region']==[]
        p.region([['1','0','0','0.1']])
        p.submit('load "fe/cube.fe"')
        p.display('r 6; showq')
        assert p.began()[-1]['payload']['manifest']['simplified']['region']==[],'a new model keeps no region'
        p.shutdown()
        p=Peer(source='fe/100grain.fe',mib=17); p.c.settimeout(30)
        grains=p.display('r 10; showq')
        manifest=p.began()[-1]['payload']['manifest']
        assert not manifest['truncated'] and not grains.facets and grains.edges,manifest
        assert int(manifest['simplified']['source_edge_count'])>202000>len(grains.edges),manifest
        p.shutdown()
    finally: client_fixture.GEOMETRY_MAX=16*1024*1024
    p=Peer(); p.c.settimeout(30)
    p.display('r 6; showq')
    manifest=p.began()[-1]['payload']['manifest']
    assert manifest['truncated'] is True and 'simplified' not in manifest,'the default ceiling is unchanged'
    p.shutdown()
    print('PASS D-301 simplified snapshots, detail region and the unchanged default ceiling')

    # D-304 (FIX-485, FIX-506): a published value that differs from a full
    # recalculation is marked old, print never shows an old one, and what is
    # current stays marked current.
    from concurrent.futures import ThreadPoolExecutor
    cube=(root/'fe/cube.fe').read_text(encoding='utf-8')
    declared='''parameter kk = 1.5
parameter ff = 2
define edge attribute wt real
define vertex attribute ww real[2]
function real fmult(real aa) { return aa*ff; }
quantity info_q info_only method facet_area global
quantity en_q energy modulus 0.1 global_method edge_length
method_instance par_m method vertex_scalar_integral scalar_integrand: kk*x^2+z
quantity par_q info_only global_method par_m
quantity att_q info_only method edge_scalar_integral scalar_integrand: 1+wt global
quantity arr_q info_only method vertex_scalar_integral scalar_integrand: x+ww[2] global
quantity fun_q info_only method vertex_scalar_integral scalar_integrand: fmult(x) global
vertices'''
    models={'target':cube.replace('vertices',declared,1)}
    models['free']=models['target'].replace('5 6  volume 1','5 6',1)
    assert models['free']!=models['target']
    for name in ('target','free'): models[name+'-q']='everything_quantities\n'+models[name]
    watched=['info_q','en_q','par_q','att_q','arr_q','fun_q','par_m','body[1]']
    # Each entry: commands, whether everything must be current, and whether the
    # volume must be (None: not checked, only the comparison with print).
    steps=[(['print 1'],True,True),(['g 3'],False,'target'),(['g 3','v'],True,True),
        (['g 3','Q'],True,True),(['g 3','recalc'],True,True),(['solve'],False,None),
        (['solve','recalc'],True,True),(['r'],False,None),(['r','recalc'],True,True),
        (['g 3','recalc','ideal_rad := 3'],True,True)]
    for change in ('kk := 2.5','ff := 3','kk += 1','set edge wt 3','edge[1].wt := 3',
            'set vertex ww[2] 4','vertex[1].ww := {5,6}','par_m.modulus := 2','info_q.modulus := 3',
            'info_q.volconst := 1','en_q.modulus := 0.3','set body[1] volconst 0.25',
            'function real fmult(real aa) { return 5*aa; }','info_q.modulus := 0; g',
            'autorecalc off; set vertex x x*1.1','par_q.modulus := 0; g'):
        steps+=[(['g 3','recalc',change],False,None),(['g 3','recalc',change,'recalc'],None,None)]
    folder=tempfile.TemporaryDirectory(prefix='evcurrent')
    for name,text in models.items(): (Path(folder.name)/(name+'.fe')).write_text(text,encoding='utf-8')
    def current_case(job):
        name,(commands,all_current,volume)=job
        peer=Peer(source=str(Path(folder.name)/(name+'.fe')))
        try:
            for c in commands: assert peer.submit(c)['payload']['outcome']=='ok',(name,commands,c)
            values=peer.query()['payload']['values']
            entries={q['name']:q for q in values['quantities']}
            entries.update({m['name']:m for q in values['quantities'] for m in q['methods'] if m['name']=='par_m'})
            entries['body[1]']=dict(values['bodies'][0],value=values['bodies'][0]['volume'])
            body=entries['body[1]']
            page=peer.page(type='body',offset='0',limit='1')['elements'][0]
            assert page['stale']==body['stale'] and values['volumes_current']==(not body['stale']),(name,commands)
            old=[q['name'] for q in values['quantities'] if q['kind'] in ('fixed','energy','info') and q['stale']]
            assert values['values_stale']==bool(old or body['stale']),(name,commands,old)
            if all_current is not None: assert values['values_stale']==(not all_current),(name,commands,old)
            if volume=='target': volume=name.startswith('target')
            if volume is not None: assert body['stale']==(not volume),(name,commands)
            fields=[w+('.volume' if w=='body[1]' else '.value') for w in watched]
            for part,first in (('p',None),('r','recalc')):
                if first: assert peer.submit(first)['payload']['outcome']=='ok'
                for i,f in enumerate(fields):
                    assert peer.submit('printf "@%s%d=%%.17g@\\n",%s'%(part,i,f))['payload']['outcome']=='ok'
            peer.shutdown()
            out=bytes(peer.output[0]).decode(errors='replace')
            for i,w in enumerate(watched):
                shown,fresh=(float(re.search('@%s%d=(.*?)@'%(part,i),out)[1]) for part in 'pr')
                near=lambda a: abs(a-fresh)<=1e-9*max(1,abs(fresh))
                # An instance of a quantity with modulus 0 is not computed.
                unused=w=='par_m' and any('par_q.modulus := 0' in c for c in commands)
                assert near(shown) or unused,(name,commands,w,'print',shown,fresh)
                assert entries[w]['stale'] or near(float(entries[w]['value'])),(name,commands,w,entries[w]['value'],fresh)
                if unused: assert entries[w]['stale'],(name,commands,w)
        finally: peer.close()
    # Without a target the cube collapses, and solve fails.
    jobs=[(name,step) for name in models for step in steps if name.startswith('target') or 'solve' not in step[0]]
    with folder, ThreadPoolExecutor(8) as pool: list(pool.map(current_case,jobs))
    print('PASS D-304 %d states: a value that differs from recalc is marked old, print is current'%len(jobs))

    p=Peer();p.c.close();assert p.p.wait(timeout=5)==3;p.close()
    print('PASS disconnect releases waiting owner and invalidates session')
except Exception:
    if p:
        p.close()
        print('engine exit',p.p.returncode,'stderr',bytes(p.output[1]).decode(errors='replace'))
        print('recent stdout',bytes(p.output[0])[-1000:].decode(errors='replace'))
    raise
finally:
    if p:p.close()
