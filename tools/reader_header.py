"""Validate the trained model before generating a C header containing only floats."""
from pathlib import Path
import hashlib
import json
import math
import struct

root = Path(__file__).resolve().parents[1]
model = (root/'models/Reader.bin').read_bytes()
info = json.loads((root/'models/Reader.json').read_text())
if (len(model) != 1928 or info['features'] != 28 or info['width'] != 16 or
        hashlib.sha256(model).hexdigest() != info['sha256']):
    raise SystemExit('Unexpected reader dimensions or checksum')
params = struct.unpack('<482f', model)
if not all(math.isfinite(f) and abs(f) <= 100 for f in params):
    raise SystemExit('Invalid reader parameters')
with (root/'build/reader_weights.h').open('w') as f:
    print('static const float reader_weights[482]={', file=f)
    for i in range(0, len(params), 8):
        print(','.join(x.hex()+'f' for x in params[i:i+8])+',', file=f)
    print('};', file=f)
