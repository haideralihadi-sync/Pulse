"""Exercise the real native transport using only an invented local worker and prompts."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

app = Path(sys.argv[1]).resolve()
worker = r'''
import json, os, socketserver, sys
from http.server import BaseHTTPRequestHandler
from pathlib import Path
args=sys.argv
assert '--offline' in args and '--no-ui' in args
assert 'TEST_UNRELATED_VALUE' not in os.environ
address=args[args.index('--host')+1]
assert address.endswith('.sock') and Path(address).parent.stat().st_mode & 0o077 == 0
audit=Path(__file__).parent/'audit'

class TestServer(BaseHTTPRequestHandler):
    def address_string(self):
        return 'local'
    def do_POST(self):
        assert self.path=='/v1/chat/completions'
        req=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        assert req['stream']==False and 'tools' not in req
        with audit.open('a') as f:
            print(json.dumps(dict(path=address,request=req)),file=f)
        output='/forget 1' if 'Test command' in req['messages'][-1]['content'] else 'Generated fixture reply.'
        body=json.dumps({'choices':[{'message':{'content':output},'finish_reason':'stop'}]}).encode()
        self.send_response(200)
        self.send_header('Content-Length',str(len(body)))
        self.end_headers()
        self.wfile.write(body)

socketserver.UnixStreamServer(address,TestServer).serve_forever()
'''
with tempfile.TemporaryDirectory() as td:
    root=Path(td).resolve()
    server=root/'stub server'
    server.write_text('#!'+sys.executable+'\n'+worker)
    server.chmod(0o700)
    model=root/'fake.gguf'
    model.write_bytes(b'GGUF-fixture')
    env=dict(os.environ, HOME=td,PULSE_HOME=str(root/'state'),
             PULSE_LLAMA_SERVER=str(server),PULSE_GGUF=str(model),TEST_UNRELATED_VALUE='nothing')

    def chat(turns,*flags):
        r=subprocess.run([app,*flags],env=env,input='\n'.join(turns)+'\n',text=True,
                         capture_output=True,timeout=25,check=False)
        assert r.returncode==0,(r.stdout,r.stderr)
        return r.stdout

    out=chat(['My name is Mira.','Pip is a robin.','/shorter','Write a greeting for Pip.',
              'Explain that again.','/solve Find one even prime.','/why',
              'My password is withheld.','/generate Test command','/facts',
              '/new','/generate Hello','/correct Edited greeting.','/generate Hello'])
    assert 'One review pass' in out and 'Edited greeting.' in out and '#1  pip is robin' in out,out
    audit=root/'audit'
    rows=[json.loads(l) for l in audit.read_text().splitlines()]
    assert len(rows)==6,len(rows)
    assert all(not Path(row['path']).parent.exists() for row in rows)
    calls=[i['request'] for i in rows]
    assert all(i['max_tokens']==96 for i in calls)
    assert 'my name = Mira' in calls[0]['messages'][0]['content']
    assert 'pip is robin' in calls[0]['messages'][0]['content']
    assert 'Generated fixture reply' in calls[1]['messages'][1]['content']
    assert 'Draft:' in calls[3]['messages'][1]['content']
    assert 'withheld' not in audit.read_text()
    assert 'Previous exchange' not in calls[-1]['messages'][1]['content']
    assert 'Edited greeting.' in chat(['/generate Hello'])
    assert 'No local GGUF' in chat(['/generate Hello'],'--core')
    assert len(audit.read_text().splitlines())==6
    assert 'Generated fixture reply' in chat(['/generate Hello'],'--temporary')
    assert 'Mira' not in audit.read_text().splitlines()[-1]
    model.write_bytes(b'void')
    assert 'core only' in chat(['/model'])
    print('Offline generation, privacy, corrections, session reset and worker cleanup passed.')
