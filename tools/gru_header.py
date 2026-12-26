"""Emit read-only quantized arrays without depending on PyTorch at build time."""
import json
from pathlib import Path
import struct
import re
from train_lm import unpack, verify, SIZE

root=Path(__file__).resolve().parents[1]
raw=(root/'models/PulseGRU.bin').read_bytes()
report=json.loads((root/'models/PulseGRU.json').read_text())
verify(raw,report)
with (root/'build/gru_weights.h').open('w') as f:
    print('#define GRU_BYTES',SIZE,file=f)
    print('#define GRU_KEY "p1-'+report['sha256'][:16]+'"',file=f)
    for name,(k,b) in zip(('emb','wi','wh','bi','bh','wo','bo'),unpack(raw)):
        print('static const float k%s = %sf;'%(name,k.hex()),file=f)
        print('static const int8_t %s[] = {'%name,file=f)
        for i in range(0,len(b),32):
            line=b[i:i+32]
            print(','.join(map(str,struct.unpack('%db'%len(line),line)))+',',file=f)
        print('};',file=f)
words=(root/'models/PulseWords.txt').read_text().splitlines()
if len(words)>4096 or words!=sorted(set(words)) or not words or not all(re.fullmatch('[a-z]{1,15}',w) for w in words):
    raise ValueError('Invalid word list')
with (root/'build/gru_words.h').open('w') as f:
    print('#define WORD_COUNT',len(words),file=f)
    print('static const char spellings[] = {',file=f)
    offsets=[]
    size=0
    for w in words:
        offsets.append(size)
        size+=len(w)+1
        print(','.join(map(str,w.encode()))+',0,',file=f)
    print('};\nstatic const uint16_t offsets[]={',file=f)
    for i in range(0,len(offsets),24):
        print(','.join(map(str,offsets[i:i+24]))+',',file=f)
    print('};',file=f)
