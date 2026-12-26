"""Train Pulse Reader using Google's remote Colab MCP service and the official CLI login."""
import argparse
import json
from pathlib import Path
import tempfile
import time
from urllib.parse import urlparse
import uuid
from train_reader import SIZE, validate

MCP = 'https://colaboratory.googleapis.com/mcp'
ROOT = Path(__file__).resolve().parents[1]
FILES = ('tools/train_reader.py', 'src/terminal/features.c', 'src/terminal/reading.h')
CPU = {'variant': 'VARIANT_CPU', 'accelerator': 'NONE', 'shape': 'SHAPE_STANDARD'}


def decode(response, request_id):
    # Long-running MCP tools can emit progress notifications ahead of the reply.
    kind = response.headers.get('Content-Type', '').split(';')[0]
    body = response.content.decode('utf-8')
    if kind == 'text/event-stream' or body.lstrip().startswith(('data:', 'event:', ':')):
        for event in body.replace('\r\n', '\n').split('\n\n'):
            data = '\n'.join(line[5:].lstrip() for line in event.splitlines() if line.startswith('data:'))
            if data:
                msg = json.loads(data)
                if msg.get('id') == request_id:
                    return msg
        raise RuntimeError('MCP stream ended without a matching response')
    try:
        return json.loads(body)
    except ValueError:
        raise RuntimeError(f'MCP transport failed ({response.status_code}, {kind})') from None


def rpc(client, tool, **arguments):
    # Google's endpoint supports one-shot JSON-RPC. Never log runtime tokens.
    call = {'jsonrpc': '2.0', 'id': str(uuid.uuid4()), 'method': 'tools/call',
            'params': {'name': tool, 'arguments': arguments}}
    for attempt in range(6):
        response = client.post(MCP, json=call, timeout=660, allow_redirects=False,
                               headers={'Accept': 'application/json, text/event-stream'})
        envelope = decode(response, call['id'])
        result = envelope.get('result', {})
        if response.status_code == 200 and 'error' not in envelope and not result.get('isError'):
            if 'structuredContent' in result:
                return result['structuredContent']
            text = result.get('content', [{}])[0].get('text', '{}') if result.get('content') else '{}'
            return json.loads(text)
        error = json.dumps(envelope).upper()
        code = next((tag for tag in ['DEADLINE_EXCEEDED','RESOURCE_EXHAUSTED','UNAVAILABLE',
                    'PERMISSION_DENIED','UNAUTHENTICATED','FAILED_PRECONDITION','NOT_FOUND',
                    'INVALID_ARGUMENT','SERVICE_DISABLED'] if tag in error), str(response.status_code))
        propagating = response.status_code == 403 and 'PROPAGATION OF THE NEW PERMISSION' in error
        retryable = propagating or code == 'RESOURCE_EXHAUSTED' or (code in ('DEADLINE_EXCEEDED','UNAVAILABLE')
                     and tool in ('create_runtime','create_session','execute_code'))
        if not retryable or attempt == 5:
            if 'AUTHENTICATION CREDENTIAL' in error:
                code = 'Google sign-in required'
            raise RuntimeError(f'{tool} failed ({code})')
        time.sleep(min(30, 2**(attempt+1)))


def run(client, session, code):
    answer = rpc(client, 'execute_code', session=session, code=code, executionId=str(uuid.uuid4()))
    if answer.get('executionError') or answer.get('outputTruncated'):
        raise RuntimeError('Colab execution failed or produced truncated output. No model imported.')


def transfer(connection, path, data=None, *, max_bytes=SIZE):
    import requests
    url = connection['url'].rstrip('/')
    parsed = urlparse(url)
    if (parsed.scheme != 'https' or not parsed.hostname or parsed.username or parsed.password or
            not parsed.hostname.endswith(('.googleusercontent.com', '.google.com', '.googleapis.com', '.colab.dev'))):
        raise ValueError('Unexpected Colab runtime proxy')
    headers = {'X-Colab-Runtime-Proxy-Token': connection['token']}
    # Use an independent request, never the Google OAuth session, on the runtime proxy.
    if data is not None:
        response = requests.put(url+'/api/contents/'+path, headers=headers, timeout=60,
                                json={'type':'file', 'format':'text', 'content':data}, allow_redirects=False)
    else:
        response = requests.get(url+'/files/'+path, headers=headers, timeout=60, allow_redirects=False,
                                stream=True)
    with response:
        if response.status_code not in (200, 201, 204):
            raise RuntimeError(f'Colab transfer failed ({response.status_code})')
        if data is None:
            body = response.raw.read(max_bytes+1, decode_content=True)
            if len(body)>max_bytes:
                raise ValueError('Unexpected output length')
            return body


def train(client, folder, check=False, use_allowance=False):
    tier = rpc(client, 'get_subscription').get('tier')
    current = rpc(client, 'list_runtimes').get('runtimes', [])
    specs = rpc(client, 'list_runtime_specs')['runtimeSpecs']
    available = any(s.get('eligible') and s.get('key') == CPU for s in specs)
    runtime = next((r for r in current if r.get('runtimeSpec') == CPU), None)
    print('Colab MCP connected. Standard CPU available:', bool(runtime or available), flush=True)
    if check:
        return
    if tier != 'SUBSCRIPTION_TIER_FREE' and not use_allowance:
        raise RuntimeError('Confirm existing Colab allowance use with --use-allowance.')
    if not runtime:
        if not available:
            raise RuntimeError('No standard CPU available. No accelerator requested.')
        runtime = rpc(client, 'create_runtime', runtime={'runtimeSpec':CPU}, requestId=str(uuid.uuid4()))
    name = runtime['name']
    print('Using a standard CPU. Opening an isolated session.', flush=True)
    job = 'pulse-' + uuid.uuid4().hex
    session = rpc(client, 'create_session', parent=name, sessionId=job)['name']
    path = 'content/' + job
    try:
        run(client, session, f"from pathlib import Path\nbase=Path('/{path}')\n"
            "(base/'tools').mkdir(parents=True)\n(base/'src/terminal').mkdir(parents=True)")
        info = rpc(client,'get_runtime',name=name)['connectionInfo']
        for item in FILES:
            source = ROOT/item
            if source.is_symlink() or not source.resolve().is_relative_to(ROOT) or source.stat().st_size>65536:
                raise ValueError('Unexpected training input')
            transfer(info, path+'/'+item, source.read_text(encoding='utf-8'))
        print('Running the SQuAD training and evaluation on Colab CPU.', flush=True)
        run(client, session, "import subprocess,sys\nsubprocess.run([sys.executable, "
            "'tools/train_reader.py'], cwd=base, check=True, timeout=540)")
        info = rpc(client,'get_runtime',name=name)['connectionInfo']
        files = {f:transfer(info,path+'/build/reader/'+f) for f in ('Reader.bin','Reader.json')}
        report = json.loads(files['Reader.json'])
        validate(files['Reader.bin'], report)
        if (report['dev']['questions'] != 11873 or report['training_questions'] != 123246 or
                report['calibration_questions'] != 3623 or report['selection_questions'] != 3450):
            raise ValueError('Invalid Colab output')
        folder.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=folder) as tmp:
            for filename,data in files.items():
                p = Path(tmp)/filename
                p.write_bytes(data)
                p.replace(folder/filename)
        print('Verified Colab model', report['sha256'])
    finally:
        # Never close another notebook or delete its VM.
        rpc(client, 'delete_session', name=session)


if __name__ == '__main__':
    from colab_cli.auth import get_credentials
    parser = argparse.ArgumentParser()
    parser.add_argument('--check',action='store_true')
    parser.add_argument('--project', required=True, help='Google Cloud quota project with the Colab API enabled')
    parser.add_argument('--use-allowance',action='store_true',help='Allow standard CPU use on a subscribed Colab account')
    args = parser.parse_args()
    try:
        with get_credentials() as session:
            session.headers['x-goog-user-project'] = args.project
            train(session, ROOT/'build/colab-reader', args.check, args.use_allowance)
    except EOFError:
        raise SystemExit('Sign in with the official colab sessions command in your terminal first.')
    except (RuntimeError, ValueError) as error:
        raise SystemExit(str(error)) from None
