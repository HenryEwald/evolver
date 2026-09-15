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
    with tempfile.TemporaryDirectory(prefix='evolver bridge ') as directory:
        path=Path(directory)/'input \u03a9 \u6f22.cmd'; path.write_text('print 24680\nprint 13579\n')
        out=Path(directory)/'output \u03a9 \u6f22.txt'
        assert p.submit('read "'+path.as_posix()+'"')['payload']['outcome']=='ok'
        assert p.submit('print 98765 >>> "'+out.as_posix()+'"')['payload']['outcome']=='ok'
        assert '98765' in out.read_text()
        assert p.submit('load "'+(root/'fe/cube.fe').as_posix()+'"')['payload']['outcome']=='ok'
    p.shutdown()
    text=bytes(p.output[0])
    assert b'REAL 4.9046537626615123 50 144 96' in text
    assert b'x'*20000 in text
    assert b'24680' in text and b'13579' in text and b'12345' in text
    print('PASS real cube multiline, MOREIN/chunk assembly, parser error recovery, READ, redirection, load, clean shutdown')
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
