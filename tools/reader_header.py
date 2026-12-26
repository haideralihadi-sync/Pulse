"""Emit only validated numeric arrays and ASCII dictionary entries."""
import argparse
from pathlib import Path
import json
import architecture
import math
from train_reader import ROOT, SHAPES, validate


def emit(folder, target):
    model = (folder/'Reader.bin').read_bytes()
    info = json.loads((folder/'Reader.json').read_text())
    params, memory = validate(model, info)
    names = ('rank_w', 'rank_b', 'rank_head', 'rank_bias',
             'check_w', 'check_b', 'check_head', 'check_bias', 'cutoff')
    with target.open('w') as f:
        architecture.emit(f, folder/'Architecture.json', info['sha256'])
        offset = 0
        for name, shape in zip(names, SHAPES):
            n = math.prod(shape)
            print(f'static const float {name}[{n}]={{', file=f)
            values = params[offset:offset+n]
            for i in range(0, n, 8):
                print(','.join(x.hex()+'f' for x in values[i:i+8])+',', file=f)
            print('};', file=f)
            offset += n
        print(f'#define TERM_COUNT {len(memory)}', file=f)
        print('static const struct {char key[12]; float bias;} term_memory[]={', file=f)
        for word, bias in memory.items():
            print('{"%s",%sf},' % (word.decode('ascii'), bias.hex()), file=f)
        if not memory:
            print('{"",0},', file=f)
        print('};', file=f)


if __name__ == '__main__':
    cli = argparse.ArgumentParser()
    cli.add_argument('--model', type=Path, default=ROOT/'models')
    cli.add_argument('--output', type=Path, default=ROOT/'build/reader_weights.h')
    args = cli.parse_args()
    emit(args.model, args.output)
