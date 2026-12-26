"""Grow a sparse residual verifier from measured errors, using cached public data only."""
import argparse
import ctypes as ct
import hashlib
from collections import defaultdict
import os
from pathlib import Path
import tempfile

import train_reader as base

DEPTH = 4
MODEL = base.ROOT/'models'


def features(articles, fn, model, table):
    import numpy as np
    ranker, check, _, memory = model
    pooled = base.pool(base.examples(articles, fn), ranker)
    score, hit, known, overlap = base.predict(pooled, check, memory)
    scratch = (ct.c_float*16)()
    extra = np.zeros((len(hit), 19), 'f')
    tokens = ((ct.c_char * 40)*32)()
    vocab = []
    i = 0
    support = defaultdict(set)
    for article in articles:
        for para in article['paragraphs']:
            body = para['context'].encode()
            for item in para['qas']:
                fn.signals(item['question'].encode(), body, scratch)
                extra[i,:16] = scratch
                size = fn.vocabulary(item['question'].encode(),tokens)
                vocab.append([tokens[j].value.decode('ascii') for j in range(size)])
                if table is None:
                    for word in vocab[-1]:
                        support[word].add(article['title'])
                i += 1
    if table is None:
        # Fit a regularized lexical bottleneck only on the fitting split.
        residual = hit.astype('f')-1/(1+np.exp(-np.clip(score,-30,30)))
        errors = defaultdict(list)
        for words, err, ok in zip(vocab,residual,pooled[4]):
            if ok:
                for word in words:
                    if word.isalpha() and len(word)<12:
                        errors[word].append(float(err))
        ranking = []
        for word, values in errors.items():
            if len(values)>=60 and len(support[word])>=20:
                correction = float(np.float32(sum(values)/(.25*len(values)+15)))
                ranking.append((abs(correction)*len(values)**.5, word, correction))
        table = dict(sorted((w,c) for _,w,c in sorted(ranking,reverse=True)[:192]))
    for i, words in enumerate(vocab):
        values = [table[w] for w in words if w in table]+[0.]
        extra[i,16:] = (sum(values), min(values), max(values))
    return (np.hstack((pooled[0], extra)), score, hit, known, overlap), table


def advance(dataset, layer):
    import numpy as np
    x, score, *rest = dataset
    selected = x[:, layer['indices']]
    w,b,out,c = [np.asarray(layer[k], 'f') for k in ('weights','bias','output','offset')]
    h = selected @ w + b
    h = np.tanh(h) if layer['activation']=='tanh' else np.maximum(0, h)
    updated = np.where(score > -100, score+h@out+c, -100)
    return np.hstack((x,h)), updated, *rest


def propose(fit, width, fan, activation, seed, lexical):
    """Choose incoming edges from the current parent's gradient, then fit a new block."""
    import numpy as np
    x, score, target = fit[:3]
    valid = score > -100
    x, score, target = x[valid],score[valid],target[valid].astype('f')
    def sigmoid(v):
        return 1/(1+np.exp(-np.clip(v,-30,30)))
    error = target-sigmoid(score)
    relevance = np.abs((error-error.mean()) @ x)/(x.std(0)+.01)
    if not lexical:
        relevance[88:91] = -1
    indices = np.argsort(-relevance, kind='stable')[:fan]
    inputs = x[:,indices].copy(order='C')
    rng = np.random.default_rng(seed)
    p = base.initial(rng, fan, width, 1)
    p[2] = p[2].ravel()
    p[2].fill(0)  # Exact identity residual at birth.
    m = [np.zeros_like(v) for v in p]
    v = [np.zeros_like(t) for t in p]
    step = 0
    for epoch in range(10):
        permutation = rng.permutation(len(score))
        for i in range(0,len(score),1024):
            ids = permutation[i:i+1024]
            data = inputs[ids]
            w,b,out,c = p
            h = data @ w+b
            h = np.tanh(h) if activation=='tanh' else np.maximum(0,h)
            delta = (sigmoid(score[ids]+h@out+c)-target[ids])/len(ids)
            dh = delta[:,None]*out*((1-h*h) if activation=='tanh' else (h>0))
            step += 1
            rate = (.008 if epoch<7 else .002)*(1-.999**step)**.5/(1-.9**step)
            for a,g,u,r in zip(p,(data.T@dh,dh.sum(0),h.T@delta,delta.sum(keepdims=True)),m,v):
                u *= .9
                u += .1*g
                r *= .999
                r += .001*g*g
                a -= rate*u/(np.sqrt(r)+1e-8)
    # Shrink residual steps to limit how far any one mutation can move a score.
    p[2] *= .5
    p[3] *= .5
    return dict(width=width, activation=activation, indices=indices.tolist(),
                weights=p[0].tolist(), bias=p[1].tolist(), output=p[2].tolist(), offset=float(p[3][0]))


def eligible(current, trial):
    return base.accept(current, trial) and trial['combined_accuracy']>=current['combined_accuracy']


def calibrate(tune, candidate, threshold):
    """Discourage a better score obtained just by refusing more questions."""
    import numpy as np
    quota = int((tune[1] >= threshold).sum())
    s = np.sort(candidate[1])[::-1]
    if 0 < quota < len(s):
        return float(np.clip((s[quota]+s[quota-1])/2, -4, 4))
    return threshold


def search(parts, threshold, layers, budget, seed):
    """Only a promoted child changes the parent of the next generation."""
    fit, tune, gate = parts
    baseline = current = base.measure(gate[1:], threshold)
    log = []
    for depth in range(len(layers), min(DEPTH, len(layers)+budget)):
        proposals = []
        best = None
        shapes = ((4,8,'tanh'),(8,16,'relu'),(12,32,'tanh'),(4,32,'relu'),(8,16,'tanh'))
        for j,(width, fan, act) in enumerate(shapes*2):
            lexical = j >= len(shapes)
            block = propose(fit, width, fan, act, seed+depth*100+j%len(shapes),lexical)
            cutoff = calibrate(tune,advance(tune,block),threshold)
            result = base.measure(advance(gate,block)[1:], cutoff)
            entry = dict(lexical=lexical,width=width, inputs=fan, activation=act, threshold=cutoff, gate=result,
                         quality=round(base.quality(result),6))
            proposals.append(entry)
            if not (eligible(current,result) and eligible(baseline,result)):
                continue
            # Prefer smaller proposals in near ties.
            value = base.quality(result)-width*(fan+2)*.000002
            if best is None or value > best[0]:
                best = value,j,block
        log.append(dict(parent_depth=depth, parent=current, proposals=proposals,
                        chosen=best[1] if best else None))
        print('Depth',depth,'scores',[item['quality'] for item in proposals],
              'selected',log[-1]['chosen'],flush=True)
        if best is None:
            break
        _,j,block = best
        layers.append(block)
        current, threshold = proposals[j]['gate'], proposals[j]['threshold']
        fit, tune, gate = [advance(data,block) for data in (fit,tune,gate)]
    return threshold, log


def run(output, budget, fresh=False, seed=None):
    from architecture import decode, encode
    if output.resolve()==MODEL.resolve():
        raise ValueError('Use a separate candidate directory')
    model = base.resume(MODEL)
    parent = hashlib.sha256((MODEL/'Reader.bin').read_bytes()).hexdigest()
    layers, threshold, table = [], model[2], None
    if seed is None:
        seed = base.SEED if fresh else base.SEED+10000
    if not fresh and (MODEL/'Architecture.json').exists():
        state = decode((MODEL/'Architecture.json').read_bytes(),parent)
        layers,threshold,table = state['layers'], state['threshold'],state['vocabulary']
    with tempfile.TemporaryDirectory() as tmp:
        fn = base.extractor(tmp)
        source = base.dataset('train', offline=True)
        parts = []
        for group in base.split(source):
            batch, table = features(group,fn,model,table)
            parts.append(batch)
        for layer in layers:
            parts = [advance(data,layer) for data in parts]
        cutoff, log = search(parts,threshold,layers,budget,seed)
        test = base.dataset('dev',offline=True)
        if {a['title'] for a in source} & {a['title'] for a in test}:
            raise ValueError('Overlapping articles')
        dev,_ = features(test,fn,model,table)
        for layer in layers:
            dev = advance(dev,layer)
    report = base.measure(dev[1:],cutoff)
    state = dict(format=3, seed=seed, parent=parent, vocabulary=table, layers=layers, threshold=cutoff, search=log, dev=report)
    encoded = encode(state)
    decode(encoded,parent)
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as stage:
        for name in ('Reader.bin','Reader.json','Architecture.json'):
            path = Path(stage)/name
            path.write_bytes(encoded if name=='Architecture.json' else (MODEL/name).read_bytes())
            path.replace(output/name)
    print('Depth',len(layers),'development',report,flush=True)


if __name__ == '__main__':
    for k in ['OMP_NUM_THREADS','OPENBLAS_NUM_THREADS','VECLIB_MAXIMUM_THREADS','MKL_NUM_THREADS']:
        os.environ[k]='1'
    cli = argparse.ArgumentParser()
    cli.add_argument('--output',type=Path,default=base.ROOT/'build/evolved')
    cli.add_argument('--rounds',type=int,choices=range(1,DEPTH+1),default=DEPTH)
    cli.add_argument('--fresh',action='store_true',help='Start from the base verifier')
    cli.add_argument('--seed',type=int,help='Use another deterministic mutation sequence')
    options = cli.parse_args()
    run(options.output,options.rounds,options.fresh,options.seed)
