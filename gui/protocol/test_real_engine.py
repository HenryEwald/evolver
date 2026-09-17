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

engine=str(Path(sys.argv[1]).resolve())
root=Path(__file__).resolve().parents[2]
class Peer:
    def __init__(self,model=True):
        self.listener=socket.socket(); self.listener.bind(('127.0.0.1',0)); self.listener.listen(1)
        self.listener.settimeout(5)
        args=[engine,'--bridge',str(self.listener.getsockname()[1]),SESSION,'-p1']
        if model: args.append(str(root/'fe/cube.fe'))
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
        while True:
            e=self.event()
            if e['message_type']==kind:return e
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
