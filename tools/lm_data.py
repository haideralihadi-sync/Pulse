"""Assemble a bounded English training sample. No local conversations, executable dataset code or gated sources."""
import argparse
import concurrent.futures
import gzip
import hashlib
import io
import json
from pathlib import Path
import re
import unicodedata

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT/'build/language-data'
NVIDIA = 'nvidia/Nemotron-Pretraining-Dataset-sample'
SOURCES = {
    'fineweb': ('HuggingFaceFW/fineweb-edu', 'default'),
    'finemath': ('HuggingFaceTB/finemath', 'finemath-4plus'),
    'arxiv': ('common-pile/arxiv_papers', 'default'),
    'cascade': ('nvidia/Nemotron-Cascade-2-SFT-Data', 'chat'),
    'kimi': ('ansulev/kimi-k2.5-550k', 'General-Distillation'),
    'openo1': ('O1-OPEN/OpenO1-SFT', 'default'),
    'hermes': ('teknium/OpenHermes-2.5', 'default'),
    'ultra': ('openbmb/UltraFeedback', 'default'),
    'nemotron': (NVIDIA,'Nemotron-CC-High-Quality'),
    'ccmath': (NVIDIA,'Nemotron-CC-MATH'),
    'dolma': ('allenai/dolma','v1_7/wiki/wiki-0000.json.gz'),
    'essential': ('EssentialAI/essential-web-v1.0','data/crawl=CC-MAIN-2013-20/train-00000-of-04233.parquet'),
}
def sample(key, page):
    import requests
    dataset,config = SOURCES[key]
    path = CACHE/f'{key}-{page}.json'
    if path.exists():
        return json.loads(path.read_text())
    if key == 'dolma':
        with requests.get('https://olmo-data.org/dolma-'+config,stream=True,timeout=50) as r:
            r.raise_for_status()
            with gzip.GzipFile(fileobj=r.raw) as f:
                if f.peek(2).startswith(b'\x1f\x8b'):
                    f = gzip.GzipFile(fileobj=f)
                rows = [{'text':json.loads(f.readline(8000000))['text'][:5000]} for _ in range(300)]
    elif key == 'essential':
        import pyarrow.parquet as pq
        url = 'https://huggingface.co/datasets/'+dataset+'/resolve/main/'+config.replace('=','%3D')
        class Ranges(io.RawIOBase):
            def __init__(self):
                self.n = 0
                self.used = 0
                self.size = None
                self.read(4)
            def readable(self): return True
            def seekable(self): return True
            def tell(self): return self.n
            def seek(self, n, whence=0):
                self.n = [0,self.n,self.size][whence]+n
                return self.n
            def read(self, n=-1):
                if self.size is not None:
                    n = self.size-self.n if n<0 else min(n,self.size-self.n)
                if not n: return b''
                self.used += n
                if self.used > 128*1024**2: raise ValueError('Range budget exceeded')
                with requests.get(url,headers={'Range':f'bytes={self.n}-{self.n+n-1}'},
                                  timeout=80,stream=True) as r:
                    if r.status_code!=206 or not r.headers['Content-Range'].startswith(f'bytes {self.n}-'):
                        raise ValueError('Range unsupported')
                    self.size = int(r.headers['Content-Range'].split('/')[-1])
                    data = r.raw.read(n)
                    if len(data)!=n: raise ValueError('Truncated parquet range')
                    self.n += len(data)
                    return data
        f = pq.ParquetFile(Ranges())
        batch = next(f.iter_batches(300, columns=['text'], use_threads=False))
        rows = [{'text':x['text'][:5000]} for x in batch.to_pylist()]
    else:
        r = requests.get('https://datasets-server.huggingface.co/rows',
                         params=dict(dataset=dataset,config=config,split='train',offset=100*page,length=100),
                         timeout=55)
        r.raise_for_status()
        rows = [x['row'] for x in r.json()['rows']]
    if not rows: raise ValueError('Empty sample')
    path.write_text(json.dumps(rows))
    return rows

def clean(text):
    text = unicodedata.normalize('NFKD',text.replace('’',"'").replace('–','-'))
    text = re.sub(r'https?://\S+|\S+@\S+\.\S+', ' ', text)
    return ' '.join(re.sub('[^ -~]',' ',text).split())

def document(row):
    if 'text' in row: return clean(row['text'])[:2200]
    if 'instruction' in row:
        if 'completions' in row:
            top = max(row['completions'],key=lambda r:float(r.get('overall_score') or 0))
            reply = top['response']
        else: reply = row['output']
        question = row['instruction']
    else:
        messages = row.get('messages') or row.get('conversations') or []
        q = next((i for i,m in enumerate(messages) if m.get('role',m.get('from')) in ('human','user')),None)
        if q is None: return ''
        a = next((m for m in messages[q+1:] if m.get('role',m.get('from')) in ('assistant','gpt')),None)
        if not a: return ''
        question,reply = [m.get('content',m.get('value')) for m in (messages[q],a)]
    if not isinstance(question,str) or not isinstance(reply,str): return ''
    question,reply = clean(question),clean(reply)
    if len(question)<5 or len(reply)<12: return ''
    return 'User: '+question[:480]+'\nPulse: '+reply[:1700]

def collect(key):
    rows=[]
    for i in range(1 if key in ('essential','dolma') else 3):
        try: rows.extend(sample(key,i))
        except Exception as exc:
            print(key, i, type(exc).__name__, str(exc).split(' for url')[0][:120], flush=True)
    print(key,len(rows),'rows',flush=True)
    return key,rows

def build(nvidia):
    CACHE.mkdir(parents=True,exist_ok=True)
    keys = [k for k,(d,_) in SOURCES.items() if nvidia or d!=NVIDIA]
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        groups = dict(pool.map(collect,keys))
    seen=set()
    docs=[]
    counts={}
    for k,rows in groups.items():
        counts[k]=[0,0]
        for row in rows:
            s = document(row)
            if (len(s)<90 or len(re.findall('[a-zA-Z]',s))<len(s)*.48 or
                    re.search(r'(?i)BEGIN .*PRIVATE KEY|password\s*[:=]|api[_ -]?key\s*[:=]',s)):
                continue
            prefix = s[:160].lower()
            if prefix in seen: continue
            seen.add(prefix)
            docs.append([k,s])
            counts[k][0]+=1
            counts[k][1]+=len(s)
    print(counts)
    payload=json.dumps(docs,separators=(',',':')).encode('ascii')
    print(len(payload),hashlib.sha256(payload).hexdigest())
    (CACHE/'public.json').write_bytes(payload)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--include-nvidia-cc',action='store_true',help='Only after reviewing and accepting the separate NVIDIA Data Agreement')
    build(parser.parse_args().include_nvidia_cc)
