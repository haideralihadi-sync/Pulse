"""Create a compact, lossless bilingual edition and check the study notes."""
import base64, gzip, json
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]


def pack_reference():
    data=json.loads(gzip.decompress((ROOT/'build/study.gz').read_bytes()))
    rows=data['verses']
    refs={str(c)+':'+str(v) for c,v,*_ in rows}
    notes=[]
    for line in (ROOT/'data/answers.tsv').read_text().splitlines():
        raw,tags,point=line.split('\t')
        keys=raw.split()
        if not keys or set(keys)-refs or not tags or not point or '<' in line:
            raise ValueError('Invalid study note '+raw)
        notes.append([keys,tags,point])
    # Compress the two languages separately, preserving all verse boundaries.
    def encode(obj):
        raw=json.dumps(obj,ensure_ascii=False,separators=(',',':')).encode()
        return base64.b64encode(gzip.compress(raw,compresslevel=9,mtime=0)).decode()
    sizes=[0]*114
    for c,v,*_ in rows:
        sizes[c-1]+=1
        assert sizes[c-1]==v
    corpus=dict(ar=[r[2] for r in rows],en=[r[3] for r in rows],counts=sizes,
                chapters=data['chapters'],notices=data['notices'])
    packed=encode(corpus)
    result=json.loads(gzip.decompress(base64.b64decode(packed)))
    assert sum(result['counts'])==6236
    assert list(zip(result['ar'],result['en']))==[(r[2],r[3]) for r in rows]
    print('Checked',len(notes),'study notes and',len(refs),'bilingual ayahs. Encoded pocket library',len(packed),'B')
    return packed,encode(notes)
