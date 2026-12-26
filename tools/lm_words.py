"""Word boundaries for optional constrained generation. Use only public fitting documents."""
from collections import Counter
from pathlib import Path
import json
import re
from train_lm import split

root=Path(__file__).resolve().parents[1]
rows=json.loads((root/'build/language-data/public.json').read_bytes())
rows=[pair for pair in rows if pair[0] in ('fineweb','dolma','finemath')]
(train,_,_),_=split(rows)
freq=Counter(w for s in train for w in re.findall(r"\b[a-z]{2,15}\b",s.lower()))
words=sorted(w for w,n in freq.items() if n>=6)
words=sorted(sorted(words,key=lambda w:-freq[w])[:4094]+['a','i'])
data=('\n'.join(words)+'\n').encode()
print(len(words),'words',len(data),'bytes')
(root/'models/PulseWords.txt').write_bytes(data)
