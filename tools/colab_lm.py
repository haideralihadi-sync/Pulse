"""Use a new Colab MCP CPU to train only on the reviewed public sample."""
import argparse
import base64
import json
from pathlib import Path
import tempfile
import uuid
import zlib
from colab_reader import CPU, ROOT, rpc, run, transfer
from train_lm import SIZE, sha, verify, split


def train(client, expected, release):
    path=ROOT/'build/language-data/public.json'
    data=path.read_bytes()
    if sha(data)!=expected or len(data)>12000000 or path.is_symlink():
        raise ValueError('Check public corpus checksum and length before uploading')
    _,stats=split(json.loads(data))
    script=ROOT/'tools/train_lm.py'
    if script.is_symlink() or script.stat().st_size>24000:
        raise ValueError('Unexpected trainer')
    current=rpc(client,'list_runtimes').get('runtimes',[])
    if any(r['runtimeSpec']==CPU for r in current):
        raise RuntimeError('A CPU is already in use. Keeping it separate.')
    print('Requesting a fresh standard CPU for public text only.',flush=True)
    runtime=rpc(client,'create_runtime',runtime={'runtimeSpec':CPU},requestId=str(uuid.uuid4()))
    name=runtime['name']
    if name in [r['name'] for r in current]:
        raise RuntimeError('Runtime is not new')
    job='pulse-'+uuid.uuid4().hex
    session=rpc(client,'create_session',parent=name,sessionId=job)['name']
    remote='content/'+job
    complete=False
    try:
        run(client,session,"from pathlib import Path\nbase=Path('/"+remote+"')\nbase.mkdir(exist_ok=True)")
        info=rpc(client,'get_runtime',name=name)['connectionInfo']
        transfer(info,remote+'/train_lm.py',script.read_text())
        encoded=base64.b64encode(zlib.compress(data)).decode()
        for i in range(0,len(encoded),750000):
            transfer(info,remote+'/chunk%08d'%i,encoded[i:i+750000])
        print('Training from scratch on Colab. Corpus hash:',expected,flush=True)
        code=("import hashlib,subprocess,sys,zlib,base64\n"
             "payload=zlib.decompress(base64.b64decode(b''.join(p.read_bytes() for p in sorted(base.glob('chunk*')))))\n"
             f"assert hashlib.sha256(payload).hexdigest()=='{expected}'\n"
             "(base/'public.json').write_bytes(payload)\n"
             "subprocess.run([sys.executable,'train_lm.py'],cwd=base,check=True,timeout=570)")
        from requests.exceptions import ReadTimeout
        try:
            run(client,session,code)
        except ReadTimeout:
            # A successful training kernel can outlive the HTTP response. Do not
            # schedule a second run. Check only this new job's artifacts below.
            print('Training response timed out. Checking for completed files.',flush=True)
        info=rpc(client,'get_runtime',name=name)['connectionInfo']
        raw=transfer(info,remote+'/PulseGRU.bin',max_bytes=SIZE)
        meta=transfer(info,remote+'/PulseGRU.json',max_bytes=16384)
        report=json.loads(meta)
        verify(raw,report)
        if report['corpus_sha256']!=expected or report['sources']!=stats:
            raise ValueError('Local and remote split disagree')
        dest=ROOT/'build/colab-lm'
        dest.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=dest) as tmp:
            for filename,body in [('PulseGRU.bin',raw),('PulseGRU.json',meta)]:
                p=Path(tmp)/filename
                p.write_bytes(body)
                p.replace(dest/filename)
        verify((dest/'PulseGRU.bin').read_bytes(),json.loads((dest/'PulseGRU.json').read_bytes()))
        complete=True
        print('Verified model',len(raw),report['sha256'],report['test'],flush=True)
    finally:
        rpc(client,'delete_session',name=session)
        if release and complete and not rpc(client,'list_sessions',parent=name).get('sessions'):
            rpc(client,'delete_runtime',name=name)
            if any(r['name']==name for r in rpc(client,'list_runtimes').get('runtimes',[])):
                raise RuntimeError('Check runtime status in Colab')
            print('Released the new training CPU.',flush=True)
        else:
            print('CPU retained. Check Colab before leaving it idle.',flush=True)

if __name__=='__main__':
    from colab_cli.auth import get_credentials
    cli=argparse.ArgumentParser()
    cli.add_argument('--project',required=True)
    cli.add_argument('--public-sha256',required=True)
    cli.add_argument('--release',action='store_true')
    args=cli.parse_args()
    with get_credentials() as client:
        client.headers['x-goog-user-project']=args.project
        train(client,args.public_sha256,args.release)
