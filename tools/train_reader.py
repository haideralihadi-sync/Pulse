"""Train a tiny evidence selector from random weights. Run from the repository root."""
import argparse
import ctypes as ct
import hashlib
import json
import os
from pathlib import Path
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
DIM, WIDTH, LIMIT, SEED = 28, 16, 48, 2761


def dataset(split):
    DATA.mkdir(parents=True, exist_ok=True)
    path = DATA / f'{split}-v2.0.json'
    if path.exists():
        body = path.read_bytes()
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
    _fields_ = [('start', ct.c_int), ('end', ct.c_int), ('features', ct.c_float * DIM)]


def extractor(folder):
    out = Path(folder) / 'features.so'
    subprocess.run(['cc', '-std=c99', '-O3', '-fPIC',
                    '-dynamiclib' if sys.platform == 'darwin' else '-shared',
                    str(ROOT / 'src/terminal/features.c'), '-o', str(out)], check=True)
    fn = ct.CDLL(str(out)).read_features
    fn.argtypes = [ct.c_char_p, ct.c_char_p, ct.POINTER(Sentence)]
    fn.restype = ct.c_int
    return fn


def examples(articles, features):
    import numpy as np
    buf = (Sentence * LIMIT)()
    raw = bytearray()
    labels, groups = bytearray(), []
    for article in articles:
        for block in article['paragraphs']:
            text = block['context']
            encoded = text.encode()
            for item in block['qas']:
                first = len(labels)
                n = features(item['question'].encode(), encoded, buf)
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
    return x, y, groups


def learn(x, y):
    import numpy as np
    rng = np.random.default_rng(SEED)
    params = [rng.normal(0, .27, (DIM, WIDTH)).astype('f'), np.zeros(WIDTH, 'f'),
              rng.normal(0, .25, WIDTH).astype('f'), np.zeros(1, 'f')]
    m = [np.zeros_like(a) for a in params]
    v = [np.zeros_like(a) for a in params]
    t = 0
    for epoch in range(12):
        order = rng.permutation(len(x))
        for offset in range(0, len(x), 1024):
            idx = order[offset:offset+1024]
            batch = x[idx]
            w, b, out, c = params
            h = np.maximum(batch @ w + b, 0)
            logits = h @ out + c
            delta = (1/(1 + np.exp(-np.clip(logits, -30, 30))) - y[idx])/len(idx)
            dh = delta[:, None] * out * (h > 0)
            grad = [batch.T @ dh, dh.sum(0), h.T @ delta, delta.sum(keepdims=True)]
            t += 1
            rate = (.005 if epoch < 8 else .0015) * (1-.999**t)**.5 / (1-.9**t)
            for p, g, a, r in zip(params, grad, m, v):
                a *= .9
                a += .1*g
                r *= .999
                r += .001*g*g
                p -= rate*a/(np.sqrt(r)+1e-8)
        if epoch in (0, 5, 11):
            print('Completed epoch', epoch+1, flush=True)
    return params


def winners(data, params):
    import numpy as np
    x, y, groups = data
    w, b, out, c = params
    scores = np.maximum(x @ w + b, 0) @ out + c
    # Require at least one exact or stem match. Blank questions always abstain.
    scores[x[:, 1] == 0] = -100
    confidence, correct, answerable, overlap = [], [], [], []
    for a, z, known in groups:
        answerable.append(known)
        if z == a:
            confidence.append(-100)
            correct.append(False)
            overlap.append(False)
            continue
        i = a + scores[a:z].argmax()
        confidence.append(scores[i])
        correct.append(bool(y[i]) and scores[i] > -100)
        overlap.append(bool(y[a + x[a:z, 0].argmax()]))
    return tuple(np.array(a) for a in [confidence, correct, answerable, overlap])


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


def train(folder):
    import numpy as np
    with tempfile.TemporaryDirectory() as tmp:
        fn = extractor(tmp)
        source = dataset('train')
        # Hold out whole articles for calibration. Do not tune on the official dev data.
        fit = [a for i,a in enumerate(source) if i%20]
        calibration = source[::20]
        x, y, groups = examples(fit, fn)
        print('Fitting', len(groups), 'questions and', len(y), 'sentences', flush=True)
        params = learn(x, y)
        valid = winners(examples(calibration, fn), params)
        cutoff = calibrate(valid)
        test = dataset('dev')
        if {a['title'] for a in source} & {a['title'] for a in test}:
            raise ValueError('Article overlap across train and evaluation')
        metrics = measure(winners(examples(test, fn), params), cutoff)
    weights = np.concatenate([p.ravel() for p in params] + [np.array([cutoff], dtype='f')])
    blob = weights.astype('<f4').tobytes()
    report = {'dataset': 'Stanford SQuAD 2.0', 'seed': SEED, 'width': WIDTH, 'features': DIM,
              'training_questions': len(groups), 'training_sentences': len(y),
              'calibration_questions': len(valid[0]), 'threshold': cutoff, 'dev': metrics,
              'bytes': len(blob), 'sha256': hashlib.sha256(blob).hexdigest()}
    folder.mkdir(parents=True, exist_ok=True)
    (folder/'Reader.bin').write_bytes(blob)
    (folder/'Reader.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    for key in ['OMP_NUM_THREADS', 'OPENBLAS_NUM_THREADS', 'VECLIB_MAXIMUM_THREADS', 'MKL_NUM_THREADS']:
        os.environ[key] = '1'
    cli = argparse.ArgumentParser()
    cli.add_argument('--output', type=Path, default=ROOT/'build/reader')
    train(cli.parse_args().output)
