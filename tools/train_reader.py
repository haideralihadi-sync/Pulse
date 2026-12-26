"""Train a tiny evidence selector from random weights. Run from the repository root."""
import argparse
import ctypes as ct
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'build/training'
SHA = {
    'train': '68dcfbb971bd3e96d5b46c7177b16c1a4e7d4bdef19fb204502738552dede002',
    'dev': '80a5225e94905956a6446d296ca1093975c4d3b3260f1d6c8f68bc2ab77182d8',
}
DIM, WIDTH, LIMIT, SEED = 64, 32, 48, 2761
HEADS, EXTRA, VERIFY = 6, 8, 16
SLOTS = 256
ENTRY = struct.Struct("<12sf")


def dataset(split, offline=False):
    DATA.mkdir(parents=True, exist_ok=True)
    path = DATA / f'{split}-v2.0.json'
    if path.exists():
        body = path.read_bytes()
    elif offline:
        raise FileNotFoundError(f"Missing cached SQuAD input {path}. No network used.")
    else:
        with urllib.request.urlopen('https://rajpurkar.github.io/SQuAD-explorer/dataset/' + path.name,
                                    timeout=120) as response:
            body = response.read(48_000_000)
    if hashlib.sha256(body).hexdigest() != SHA[split]:
        raise ValueError(f'{split} SQuAD checksum mismatch')
    if not path.exists():
        with tempfile.TemporaryDirectory(dir=DATA) as tmp:
            copy = Path(tmp) / path.name
            copy.write_bytes(body)
            copy.replace(path)
    return json.loads(body)['data']


class Sentence(ct.Structure):
    _fields_ = [('start', ct.c_int), ('end', ct.c_int), ('features', ct.c_float * DIM),
                ('covered', ct.c_uint), ('search_ok', ct.c_uint)]


def extractor(folder):
    out = Path(folder) / 'features.so'
    subprocess.run(['cc', '-std=c99', '-O3', '-fPIC',
                    '-dynamiclib' if sys.platform == 'darwin' else '-shared',
                    str(ROOT / 'src/terminal/features.c'), '-o', str(out)], check=True)
    lib = ct.CDLL(str(out))
    fn = lib.read_features
    fn.vocabulary = lib.read_vocabulary
    fn.vocabulary.argtypes = [ct.c_char_p, ct.POINTER(ct.c_char * 40)]
    fn.vocabulary.restype = ct.c_int
    fn.signals = lib.read_signals
    fn.signals.argtypes = [ct.c_char_p, ct.c_char_p, ct.POINTER(ct.c_float)]
    fn.signals.restype = None
    fn.terms = lib.read_terms
    fn.terms.argtypes = [ct.c_char_p, ct.POINTER(ct.c_char * 40)]
    fn.terms.restype = ct.c_int
    fn.argtypes = [ct.c_char_p, ct.c_char_p, ct.POINTER(Sentence)]
    fn.restype = ct.c_int
    return fn


def examples(articles, features):
    import numpy as np
    buf = (Sentence * LIMIT)()
    raw = bytearray()
    terms = ((ct.c_char * 40) * 24)()
    labels, groups, missing = bytearray(), [], []
    for article in articles:
        for block in article['paragraphs']:
            text = block['context']
            encoded = text.encode()
            for item in block['qas']:
                first = len(labels)
                question = item['question'].encode()
                n = features(question, encoded, buf)
                missing.append(tuple(terms[j].value for j in range(features.terms(question, terms))
                                     if n and not (buf[0].covered >> j & 1)))
                spans = set()
                for a in item['answers']:
                    pos = a['answer_start']
                    begin = len(text[:pos].encode())
                    spans.add((begin, begin + len(a['text'].encode())))
                for i in range(n):
                    r = buf[i]
                    raw.extend(bytes(r.features))
                    labels.append(any(r.start <= l and h <= r.end for l, h in spans))
                groups.append((first, first + n, bool(spans)))
    x = np.frombuffer(raw, dtype=np.float32).reshape(-1, DIM)
    y = np.frombuffer(labels, dtype=np.uint8).astype(np.float32)
    return x, y, groups, missing


def measure(results, threshold):
    score, hit, known, baseline = results
    use = score >= threshold
    count = int(known.sum())
    return {
        'questions': len(hit), 'answerable': count,
        'overlap_top1': int(baseline.sum()), 'model_top1': int(hit.sum()),
        'returned': int(use.sum()), 'supported': int((use & hit).sum()),
        'unanswerable_rejected': int((~use & ~known).sum()),
        'combined_accuracy': round(float(((use & hit) | (~use & ~known)).mean()), 5),
    }


def calibrate(results):
    # SQuAD has more positives than negatives in training. Balance the two
    # groups without using dev labels or favoring universal abstention.
    score, hit, known, _ = results
    def quality(t):
        support = float((hit[known] & (score[known] >= t)).mean())
        reject = float((score[~known] < t).mean())
        return 2 * support * reject / max(1e-8, support+reject)
    return max((i/100 for i in range(-400, 401)), key=quality)


# The first output is shared. Only one residual head runs per question.
SHAPES = [(DIM, WIDTH), (WIDTH,), (HEADS, WIDTH), (HEADS,),
          (DIM+EXTRA, VERIFY), (VERIFY,), (1, VERIFY), (1,), (1,)]
FLOATS = sum(math.prod(s) for s in SHAPES)
SIZE = FLOATS*4+SLOTS*ENTRY.size


def routes(x):
    import numpy as np
    return np.select([x[:, 18]>0, x[:, 19]>0, (x[:, 20]+x[:, 21])>0, x[:, 22]>0],
                     [1, 2, 3, 4], default=5).astype(np.int32)


def initial(rng, inputs, hidden, heads):
    import numpy as np
    return [rng.normal(0, (2/inputs)**.5, (inputs, hidden)).astype('f'), np.zeros(hidden, 'f'),
            rng.normal(0, .12, (heads, hidden)).astype('f'), np.zeros(heads, 'f')]


def forward(x, params, route):
    import numpy as np
    w, b, out, c = params
    h = np.maximum(x @ w + b, 0)
    logits = h @ out[0] + c[0]
    if route is not None:
        logits += (h * out[route]).sum(1) + c[route]
    return h, logits


def learn(x, y, params, route, weights, rng, epochs, rate):
    """Adam over full replay plus an optional boost on verified errors."""
    import numpy as np
    m = [np.zeros_like(p) for p in params]
    v = [np.zeros_like(p) for p in params]
    t = 0
    for epoch in range(epochs):
        order = rng.permutation(len(x))
        for offset in range(0, len(x), 2048):
            idx = order[offset:offset+2048]
            batch = x[idx]
            r = None if route is None else route[idx]
            h, logits = forward(batch, params, r)
            delta = (1/(1+np.exp(-np.clip(logits, -30, 30))) - y[idx])/len(idx)
            if weights is not None:
                delta *= weights[idx]
            out = params[2]
            if r is not None:
                mask = np.zeros((len(idx), HEADS), dtype='f')
                mask[:, 0] = 1
                mask[np.arange(len(idx)), r] = 1
                dout = mask * delta[:, None]
            else:
                dout = delta[:, None]
            dh = (dout @ out) * (h > 0)
            grad = [batch.T @ dh, dh.sum(0), dout.T @ h, dout.sum(0)]
            t += 1
            lr = rate * (.3 if epoch >= epochs*.7 else 1) * (1-.999**t)**.5 / (1-.9**t)
            for p, g, a, b in zip(params, grad, m, v):
                a *= .9
                a += .1*g
                b *= .999
                b += .001*g*g
                p -= lr*a/(np.sqrt(b)+1e-8)


def pool(data, ranker):
    """Choose the first best eligible sentence and pool evidence across competitors."""
    import numpy as np
    x, y, groups, missing = data
    a, z, known = np.asarray(groups, dtype=np.int64).T
    owner = np.repeat(np.arange(len(a)), z-a)
    scores = np.empty(len(x), 'f')
    for i in range(0, len(x), 8192):
        rows = x[i:i+8192]
        scores[i:i+8192] = forward(rows, ranker, routes(rows))[1]
    valid = x[:, 1] > 0
    scores[~valid] = -100

    def maximum(s):
        top = np.full(len(a), -100, dtype='f')
        np.maximum.at(top, owner, s)
        return top

    def first(s, top):
        best = np.full(len(a), len(s))
        np.minimum.at(best, owner, np.where(s == top[owner], np.arange(len(s)), len(s)))
        return best

    top = maximum(scores)
    has = top > -100
    winner = first(scores, top)
    # A sentinel row represents questions without a single candidate.
    target = np.append(y, np.float32(0))
    overlap = target[first(x[:, 0], maximum(x[:, 0]))].astype(bool)
    hit = (target[winner] > 0) & has
    rows = np.zeros((len(a), DIM+EXTRA), 'f')
    rows[has, :DIM] = x[winner[has]]
    runner = scores.copy()
    runner[winner[has]] = -100
    second = maximum(runner)
    second[second == -100] = -8
    mass = np.exp(scores - top[owner]) * valid
    def total(values):
        return np.bincount(owner, weights=values, minlength=len(a))
    normal = np.maximum(total(mass), 1)
    count = total(valid)
    extra = np.column_stack([top/5, second/5, (top-second)/8, 1/normal,
                             total(mass*x[:, 0])/normal, total(mass*x[:, 1])/normal,
                             count/np.maximum(1, z-a), (count == 1)])
    rows[has, DIM:] = extra[has]
    return rows, hit, known.astype(bool), overlap, has, winner, owner, missing


def predict(pooled, verifier, memory):
    import numpy as np
    rows, hit, known, overlap, has = pooled[:5]
    score = forward(rows, verifier, None)[1]
    score += np.clip([sum(memory.get(w, 0) for w in terms) for terms in pooled[7]], -2, 2)
    score[~has] = -100
    return score, hit, known, overlap


def refine_memory(pooled, score, memory):
    """Fit a bounded residual for repeatedly missing terms, with shrinkage."""
    from collections import defaultdict
    import numpy as np
    residual = pooled[1].astype('f') - 1/(1+np.exp(-np.clip(score, -30, 30)))
    observations = defaultdict(list)
    for terms, err, has in zip(pooled[7], residual, pooled[4]):
        if has:
            for term in terms:
                if term.isalpha() and len(term)<12:
                    observations[term].append(float(err))
    candidates = []
    for word, values in observations.items():
        n = len(values)
        if n >= 20:
            gain = memory.get(word, 0) + .75*sum(values)/(.25*n+5)
            bias = float(np.float32(max(-1.5, min(1.5, gain))))
            candidates.append((abs(bias)*math.sqrt(n), word, bias))
    return dict(sorted((word, bias) for _, word, bias in sorted(candidates, reverse=True)[:SLOTS]))


def replay(data, pooled, score, threshold):
    """Do not generate labels. Only upweight training errors with span supervision."""
    import numpy as np
    hit, known = pooled[1:3]
    has, winner, owner = pooled[4:7]
    wrong = has & ((known & ~hit) | ((score >= threshold) & ~known))
    missed = has & hit & (score < threshold)
    weights = np.ones(len(owner), 'f')
    weights[winner[wrong]] += .40
    weights[(wrong[owner] | missed[owner]) & (data[1] > 0)] += .45
    return weights, int(wrong.sum()), int(missed.sum())


def quality(metrics):
    support = metrics['supported']/metrics['answerable']
    reject = metrics['unanswerable_rejected']/(metrics['questions']-metrics['answerable'])
    return 2*support*reject/max(1e-8, support+reject)


def accept(old, candidate):
    """Require stronger balanced performance, limit any tradeoff on each task."""
    if any(old[k] != candidate[k] for k in ('questions', 'answerable')):
        raise ValueError('Different evaluation populations')
    n = old['answerable']
    return (quality(candidate) > quality(old)+.001 and
            candidate['model_top1'] >= old['model_top1']-.005*n and
            candidate['supported'] >= old['supported']-.02*n and
            candidate['unanswerable_rejected'] >= old['unanswerable_rejected']-.02*(old['questions']-n))


def improve(fit, calibration, gate, rounds, start=None):
    import numpy as np
    rng = np.random.default_rng(SEED)
    if start is None:
        ranker = initial(rng, DIM, WIDTH, HEADS)
        verifier = initial(rng, DIM+EXTRA, VERIFY, 1)
        memory = {}
    else:
        ranker, verifier, cutoff, memory = start
    route = routes(fit[0])
    history = []
    current = None
    for step in range(rounds+1):
        attempt = {'round':step}
        proposed_memory = memory
        joint = step and history[-1]['accepted']
        if step:
            score = predict(training, verifier, memory)[0]
            weights, wrong, missed = replay(fit, training, score, cutoff)
            proposed_memory = refine_memory(training, score, memory)
            attempt.update(wrong_winners=wrong, missed_support=missed,
                           update='neural+memory' if joint else 'memory')
        else:
            weights = None
        trial = [p.copy() for p in ranker]
        check = [p.copy() for p in verifier]
        if joint or (not step and start is None):
            learn(*fit[:2], trial, route, weights, rng, 4 if step else 12,
                  .0015/step**.5 if step else .004)
        pooled = pool(fit, trial)
        if joint or (not step and start is None):
            rows, hit, known, _, has = pooled[:5]
            # For answerable questions a wrong winner must also be rejected.
            learn(rows[has], hit[has].astype('f'), check, None, None, rng,
                  6 if step else 18, .0015 if step else .005)
        if step or start is None:
            proposed = calibrate(predict(pool(calibration, trial), check, proposed_memory))
        else:
            proposed = cutoff
        metrics = measure(predict(pool(gate, trial), check, proposed_memory), proposed)
        approved = current is None or (accept(current, metrics) and accept(history[0]['gate'], metrics))
        attempt.update(threshold=proposed, gate=metrics, balanced=round(quality(metrics), 6),
                       accepted=approved)
        history.append(attempt)
        print(json.dumps(attempt), flush=True)
        if approved:
            ranker, verifier, cutoff, current, training = trial, check, proposed, metrics, pooled
            memory = proposed_memory
        elif not joint:
            break  # Both the joint update and the memory-only fallback failed.
    return ranker, verifier, cutoff, memory, history


def validate(blob, report):
    if (len(blob) != SIZE or report.get('format') != 'pulse-reader-2.5' or
            report.get('features') != DIM or report.get('width') != WIDTH or
            report.get('sha256') != hashlib.sha256(blob).hexdigest()):
        raise ValueError('Unexpected reader format, dimensions or checksum')
    params = struct.unpack_from(f'<{FLOATS}f', blob)
    if not all(math.isfinite(f) and abs(f)<=100 for f in params) or abs(params[-1])>4:
        raise ValueError('Invalid reader parameters')
    memory = {}
    for key, bias in ENTRY.iter_unpack(blob[4*FLOATS:]):
        if key == bytes(12) and bias == 0:
            continue
        word = key.rstrip(b'\x00')
        if (not word.isalpha() or not word.islower() or len(word)>=12 or
                (memory and word<=next(reversed(memory))) or not abs(bias)<=1.5):
            raise ValueError('Invalid term memory')
        memory[word] = bias
    if report['terms']!=len(memory) or not math.isclose(report['threshold'], params[-1], abs_tol=1e-6):
        raise ValueError('Reader report does not match memory or threshold')
    return params, memory


def resume(folder):
    import numpy as np
    values, memory = validate((folder/'Reader.bin').read_bytes(), json.loads((folder/'Reader.json').read_text()))
    params = []
    offset = 0
    for shape in SHAPES:
        end = offset+math.prod(shape)
        params.append(np.array(values[offset:end], 'f').reshape(shape))
        offset = end
    return params[:4], params[4:8], values[-1], memory


def pack(ranker, verifier, cutoff, memory):
    import numpy as np
    weights = np.concatenate([p.ravel() for p in ranker+verifier]+[np.array([cutoff], 'f')])
    table = b''.join(ENTRY.pack(k,v) for k,v in sorted(memory.items()))
    return weights.astype('<f4').tobytes()+table.ljust(SLOTS*ENTRY.size, b'\x00')


def split(articles):
    parts = ([a for i,a in enumerate(articles) if i%20], articles[::40], articles[20::40])
    if len({a['title'] for a in articles}) != len(articles):
        raise ValueError('Duplicate article in training data')
    return parts


def train(folder, rounds, warm):
    if folder.resolve() == (ROOT/'models').resolve():
        raise ValueError('Use a candidate directory separate from the shipped reader')
    start = resume(ROOT/'models') if warm else None
    with tempfile.TemporaryDirectory() as tmp:
        fn = extractor(tmp)
        source = dataset('train')
        fit, calibration, gate = [examples(a, fn) for a in split(source)]
        print('Fitting', len(fit[2]), 'questions and', len(fit[1]), 'sentences', flush=True)
        ranker, verifier, cutoff, memory, history = improve(fit, calibration, gate, rounds, start)
        # Only the winning checkpoint sees development examples, once selection is over.
        test = dataset('dev')
        if {a['title'] for a in source} & {a['title'] for a in test}:
            raise ValueError('Article overlap across train and evaluation')
        evaluation = predict(pool(examples(test, fn), ranker), verifier, memory)
        metrics = measure(evaluation, cutoff)
    blob = pack(ranker, verifier, cutoff, memory)
    report = {
        'format':'pulse-reader-2.5', 'dataset':'Stanford SQuAD 2.0', 'seed':SEED,
        'width':WIDTH, 'features':DIM, 'specialists':HEADS-1, 'verifier_width':VERIFY,
        'terms':len(memory), 'training_questions':len(fit[2]), 'training_sentences':len(fit[1]),
        'calibration_questions':len(calibration[2]), 'selection_questions':len(gate[2]),
        'parent':hashlib.sha256(pack(*start)).hexdigest() if start else None,
        'rounds':history, 'selected_round':max(t['round'] for t in history if t['accepted']),
        'threshold':cutoff, 'dev':metrics, 'bytes':len(blob), 'sha256':hashlib.sha256(blob).hexdigest()}
    validate(blob, report)
    folder.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        for name, body in [('Reader.bin', blob), ('Reader.json', (json.dumps(report, indent=2)+'\n').encode())]:
            path = Path(tmp)/name
            path.write_bytes(body)
            path.replace(folder/name)
    print('Selected round', report['selected_round'], 'Development', metrics, flush=True)


if __name__ == '__main__':
    for key in ['OMP_NUM_THREADS', 'OPENBLAS_NUM_THREADS', 'VECLIB_MAXIMUM_THREADS', 'MKL_NUM_THREADS']:
        os.environ[key] = '1'
    cli = argparse.ArgumentParser()
    cli.add_argument('--output', type=Path)
    cli.add_argument('--rounds', type=int, choices=range(9), default=4)
    cli.add_argument('--resume', action='store_true', help='Start with the checked-in model')
    args = cli.parse_args()
    train(args.output or ROOT/('build/improve' if args.resume else 'build/reader'), args.rounds, args.resume)
