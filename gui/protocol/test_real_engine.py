"""Real interpreter integration checks; stdlib development harness, no mock."""
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
from client_fixture import Decoder, SESSION, frame, message
import geometry_fixture

engine=str(Path(sys.argv[1]).resolve())
root=Path(__file__).resolve().parents[2]
class Peer:
    def __init__(self,model=True,source='fe/cube.fe'):
        self.listener=socket.socket(); self.listener.bind(('127.0.0.1',0)); self.listener.listen(1)
        self.listener.settimeout(5)
        args=[engine,'--bridge',str(self.listener.getsockname()[1]),SESSION,'-p1']
        if model: args.append(str(root/source))
        if len(sys.argv)>2: args=[sys.argv[2],'-batch','-ex','run','-ex','bt','--args']+args
        env=os.environ.copy(); env['EVOLVERPATH']=str(root/'fe')+os.pathsep+str(root/'doc')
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
    assert b'REAL 4.9046537626615123 50 144 96' in text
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
    assert values['counts']=={'vertices':'14','edges':'36','facets':'24',
        'bodies':'1','facetedges':'72','quantities':'0','parameters':'1'},values['counts']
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
    assert after['payload']['values']['total_energy']=='5.1124931277273973',\
        after['payload']['values']['total_energy']
    p.submit('r');p.submit('g 10')
    refined=p.values()
    assert refined['counts']['vertices']=='50' and refined['counts']['edges']=='144'
    assert refined['counts']['facets']=='96'
    assert refined['total_energy']=='4.9046537626615123',refined['total_energy']
    body=refined['bodies'][0]
    # The retained CLI baseline prints 15 significant digits; the published
    # strings carry the full 17, so compare numerically at 1e-12 relative.
    assert abs(float(body['volume'])-1.00000000429515)<=1e-12,body['volume']
    assert abs(float(body['pressure'])-3.27089373812904)<=1e-12*3.3,body['pressure']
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
    assert b'AFTERQUERY 4.9046537626615123 96' in bytes(p.output[0])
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
    assert values['counts']=={'vertices':'26','edges':'96','facets':'72',
        'bodies':'2','facetedges':'216','quantities':'0','parameters':'0'},values['counts']
    assert values['total_energy']=='3.3480762113533178',values['total_energy']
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
    assert begin['payload']['encoding']=='evolver-primitives-v1',begin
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
    assert size==len(p.d.visible)==64+216*len(big.facets)+88*len(big.edges)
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
