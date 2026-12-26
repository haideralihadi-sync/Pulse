"""Fit an independent byte BPE and prepare a checked training seed on the host."""

import os

os.environ.setdefault("RAYON_NUM_THREADS", "5")
from collections import Counter
from tokenizers import Tokenizer, Regex, models, pre_tokenizers, trainers
from corpus import V, digest, split_id, parquet, pack, export_merges, seed_inputs
from pathlib import Path
import random
import json
import numpy as np
from shards import PLAN

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/v4"
CACHE = OUT / "cache"


def documents():
    yield from seed_inputs(ROOT)
    for name, limit in [("daily", 3000), ("hermes", 16000), ("constraints", 5000), ("mathqa", 5000)]:
        path = CACHE / (name + ".parquet")
        spec = next(item for item in PLAN if item["name"] == name)
        if path.stat().st_size != spec["size"] or digest(path.read_bytes()) != spec["digest"]:
            raise ValueError("Wrong input file for " + name)
        for d in parquet(path, limit):
            yield name, d


def train():
    OUT.mkdir(parents=True, exist_ok=True)
    tok = Tokenizer(models.BPE())
    tok.pre_tokenizer = pre_tokenizers.Sequence(
        [
            pre_tokenizers.ByteLevel(add_prefix_space=False, use_regex=False),
            pre_tokenizers.Split(
                Regex("Ġ?[A-Za-z]+|[0-9]|Ġ?[^A-Za-z0-9ĠĊĉč]+|[ĠĊĉč]"), behavior="isolated"
            ),
        ]
    )
    rows = []
    seen = set()
    for name, doc in documents():
        key = split_id(doc)
        if key in seen:
            continue
        seen.add(key)
        rows.append((name, doc, key % 101 == 0))
    rng = random.Random(199)
    rng.shuffle(rows)
    print(len(rows), "documents, fitting vocabulary", flush=True)
    trainer = trainers.BpeTrainer(
        vocab_size=V,
        initial_alphabet=pre_tokenizers.ByteLevel.alphabet(),
        min_frequency=3,
        max_token_length=40,
        show_progress=False,
        special_tokens=["<bos>", "<end>", "<user>", "<assistant>", "<pad>"],
    )
    tok.train_from_iterator((s for _, d, test in rows if not test for s in d), trainer)
    config = json.loads(tok.to_str())
    config["added_tokens"] = []
    tok = Tokenizer.from_str(json.dumps(config))
    tok.save(str(OUT / "tokenizer.json"))
    export_merges(tok, OUT / "merges.bin")
    streams = {k: [] for k in ("base", "teach", "chat", "valid", "answer_valid")}
    examples = Counter()
    for i in range(0, len(rows), 256):
        part = rows[i : i + 256]
        for (name, d, test), seq in zip(part, pack(tok, [doc for _, doc, _ in part])):
            if test:
                streams["valid"].append(seq)
                if len(d) > 1:
                    streams["answer_valid"].append(seq)
            else:
                # A compact startup set lets downloads overlap GPU training.
                if name in ("hermes", "constraints", "mathqa") and examples[name] >= 900:
                    continue
                if name == "squad" and examples[name] >= 4600:
                    continue
                target = (
                    "teach"
                    if name in ("squad", "exercises", "daily")
                    else "chat" if len(d) > 1 else "base"
                )
                streams[target].append(seq)
                examples[name] += 1
    arrays = {k: np.concatenate(s) for k, s in streams.items()}
    np.savez_compressed(OUT / "seed.npz", **arrays)
    report = dict(
        documents=dict(examples),
        tokens={k: len(v) for k, v in arrays.items()},
        tokenizer_rows=sum(1 for _, _, test in rows if not test),
        hashes={
            f: digest((OUT / f).read_bytes()) for f in ["merges.bin", "tokenizer.json", "seed.npz"]
        },
    )
    (OUT / "seed.json").write_text(json.dumps(report, indent=2) + "\n")
    print(report)


if __name__ == "__main__":
    train()
