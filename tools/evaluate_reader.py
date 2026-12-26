"""Score the actual compiled C reader against the official SQuAD 2.0 dev split."""
import argparse
import ctypes as ct
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from train_reader import ROOT, dataset
from reader_header import emit


def evaluate(folder, offline=False, original=False):
    metrics = dict(questions=0, answerable=0, model_top1=0, returned=0,
                   supported=0, unanswerable_rejected=0)
    with tempfile.TemporaryDirectory() as tmp:
        emit(folder, Path(tmp)/'reader_weights.h')
        lib = Path(tmp)/'reader.so'
        subprocess.run(['cc', '-std=c99', '-O2', '-fPIC', '-I'+tmp,
                        '-dynamiclib' if sys.platform == 'darwin' else '-shared',
                        str(ROOT/'src/terminal/features.c'), str(ROOT/'src/terminal/selector.c'),
                        '-lm', '-o', str(lib)], check=True)
        binary = ct.CDLL(str(lib))
        evolved = (folder/'Architecture.json').exists() and not original
        binary.select_architecture(int(evolved))
        select = binary.select_sentence
        select.argtypes = [ct.c_char_p, ct.c_char_p, ct.POINTER(ct.c_int),
                           ct.POINTER(ct.c_int), ct.POINTER(ct.c_float), ct.c_int]
        select.restype = ct.c_int
        start, end, value = ct.c_int(), ct.c_int(), ct.c_float()
        for article in dataset('dev',offline=offline):
            for paragraph in article['paragraphs']:
                text = paragraph['context']
                body = text.encode()
                for item in paragraph['qas']:
                    keep = select(item['question'].encode(), body, ct.byref(start),
                                  ct.byref(end), ct.byref(value), 0)
                    correct = False
                    for ref in item['answers']:
                        left = len(text[:ref['answer_start']].encode())
                        right = left + len(ref['text'].encode())
                        if start.value <= left and right <= end.value:
                            correct = True
                    metrics['questions'] += 1
                    metrics['answerable'] += bool(item['answers'])
                    metrics['model_top1'] += correct
                    metrics['returned'] += keep
                    metrics['supported'] += correct and keep
                    metrics['unanswerable_rejected'] += not item['answers'] and not keep
    print(json.dumps(metrics, indent=2))
    report = 'Architecture.json' if evolved else 'Reader.json'
    expected = json.loads((folder/report).read_text())['dev']
    if any(expected[key] != val for key,val in metrics.items()):
        raise SystemExit('The compiled reader differs from its evaluation report.')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--model', type=Path, default=ROOT/'models')
    parser.add_argument('--offline', action='store_true')
    parser.add_argument('--base',action='store_true')
    args = parser.parse_args()
    evaluate(args.model,args.offline,args.base)
