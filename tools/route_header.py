"""Embed the frozen format model and vocabulary in native builds."""
import re
import json
from pathlib import Path
import ast

root = Path(__file__).resolve().parents[1]
code = (root/'web/route.js').read_text()
vocab = re.search(r"const tokens=\((.*?)\)\.split\(' '\)", code, re.S)[1]
tokens = ''.join(ast.literal_eval(x.strip().rstrip('+')) for x in vocab.splitlines() if x.strip()).split()
weights = (root/'models/Route.bin').read_bytes()
assert len(weights) == (len(tokens)+4)*21 == 1974
with (root/'build/route.h').open('w') as out:
    print('static const char *const vocabulary[]={'+','.join(map(json.dumps,tokens))+'};',file=out)
    print('static const unsigned char weights[]={',file=out)
    for i in range(0,len(weights),32):
        print(','.join(map(str,weights[i:i+32]))+',',file=out)
    print('};',file=out)
