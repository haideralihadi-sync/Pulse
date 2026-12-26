"""Validate the bounded architecture format before emitting C literals."""
import hashlib
import json
import math


def canonical(state):
    return json.dumps(state, sort_keys=True, separators=(',',':'), allow_nan=False).encode()


def encode(state):
    digest = hashlib.sha256(canonical(state)).hexdigest()
    return (json.dumps(dict(state,sha256=digest),indent=2,allow_nan=False)+'\n').encode()


def decode(data,parent):
    if len(data)>131072:
        raise ValueError('Oversized architecture')
    s = json.loads(data)
    digest = s.pop('sha256')
    if digest!=hashlib.sha256(canonical(s)).hexdigest() or s['format']!=3 or s['parent']!=parent:
        raise ValueError('Unexpected architecture, checksum or base checkpoint')
    if len(s['layers'])>4 or not abs(s['threshold'])<=4:
        raise ValueError('Invalid depth or threshold')
    vocabulary = s['vocabulary']
    if len(vocabulary)>192 or not all(w.isascii() and w.isalpha() and w.islower() and
            len(w)<12 and abs(b)<=4 for w,b in vocabulary.items()):
        raise ValueError('Invalid vocabulary')
    n = 91
    for layer in s['layers']:
        w, indices = layer['width'],layer['indices']
        if (type(w)!=int or w not in (4,8,12) or layer['activation'] not in ('relu','tanh')
                or len(indices) not in (8,16,32) or len(set(indices))!=len(indices)
                or not all(type(i)==int and 0<=i<n for i in indices)
                or len(layer['weights'])!=len(indices)):
            raise ValueError('Invalid architecture edges')
        for row in layer['weights']+[layer['bias'],layer['output']]:
            if len(row)!=w or not all(type(a) in (float,int) and abs(a)<=100 for a in row):
                raise ValueError('Invalid weights')
        if not math.isfinite(layer['offset']) or abs(layer['offset'])>100:
            raise ValueError('Invalid offset')
        n += w
    return s


def emit(file, path, parent):
    """Compile each block with its actual fan-in and width. No executable model text."""
    state = decode(path.read_bytes(), parent) if path.exists() else {'layers':[]}
    layers = state['layers']
    print('#define REFINEMENTS',len(layers),file=file)
    total = 0
    if layers:
        print('static const float reader_cut = '+float(state['threshold']).hex()+'f;',file=file)
        print('#define VOCAB_COUNT', len(state['vocabulary']),file=file)
        print('static const struct {char word[12]; float bias;} lexicon[]={',file=file)
        for word,bias in sorted(state['vocabulary'].items()):
            print('{"%s",%sf},'%(word,float(bias).hex()),file=file)
            total += 16
        if not state['vocabulary']:
            print('{"",0},',file=file)
        print('};',file=file)
    for i,layer in enumerate(layers):
        values = [w for row in layer['weights'] for w in row]+layer['bias']+layer['output']+[layer['offset']]
        indices = layer['indices']
        total += len(values)*4+len(indices)
        print('static const unsigned char edges%d[]={%s};' % (i,','.join(map(str,indices))),file=file)
        print('static const float block%d[]={'%i,file=file)
        for j in range(0,len(values),8):
            print(','.join(float(x).hex()+'f' for x in values[j:j+8])+',',file=file)
        print('};',file=file)
    print('#define REFINEMENT_BYTES',total+(4 if layers else 0),file=file)
    if layers:
        print('static const struct {int fan,width,smooth; const unsigned char *edge; const float *weight;} blocks[]={',file=file)
        for i,layer in enumerate(layers):
            print('{%d,%d,%d,edges%d,block%d},'%(len(layer['indices']),layer['width'],
                                               layer['activation']=='tanh',i,i),file=file)
        print('};',file=file)
