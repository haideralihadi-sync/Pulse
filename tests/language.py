"""Check native predictions on every held-out character without NumPy."""
import hashlib, json, subprocess, sys
from pathlib import Path
from collections import Counter
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from quran_data import load, ROOT, DIST

report=json.loads((ROOT/'models/training.json').read_text())
_,verses=load()
samples=[]
counts=[Counter(),Counter(),Counter()]
for i,(_,_,ar,en,ww) in enumerate(verses,1):
    for field,s in enumerate((ar,' '.join(w[1] for w in ww).lower(),en.lower())):
        if i%20: counts[field].update(s)
        else: samples.append((field,s))
baseline=[c.most_common(1)[0][0] for c in counts]
correct=sum(s.count(baseline[f]) for f,s in samples)
print('Most frequent training character per field',correct,'/',report['validation'])

for name,key in [('Pulse-eval','eval_sha256'),('Pulse-Language','sha256')]:
    path=ROOT/'models'/(name+'.bin')
    assert hashlib.sha256(path.read_bytes()).hexdigest()==report[key]
    rows=samples if key=='eval_sha256' else samples[:9]
    stream=''.join(str(-1-f)+'\n'+''.join(str(ord(c))+'\n' for c in s) for f,s in rows)
    output=subprocess.check_output([ROOT/'build/language-test',path],input=stream.encode())
    predicted=list(map(int,output.split()))
    assert len(predicted)==sum(len(s) for _,s in rows)
    if key=='eval_sha256':
        it=iter(predicted)
        hits=[0,0,0]
        for f,s in rows:
            hits[f]+=sum(next(it)==ord(c) for c in s)
        for got,expected in zip(hits,report['by_field'].values()):
            assert abs(got-expected['correct'])<=2, (hits,expected)
        assert sum(hits)>correct and len(predicted)==report['validation']
        print('Native validation',hits,sum(hits),'/',len(predicted))
    else:
        fixture={'rows': rows,'predictions': predicted}
        (ROOT/'build/language-fixtures.json').write_text(json.dumps(fixture))
        print('Final model read and scored',len(predicted),'characters for JavaScript parity check')
