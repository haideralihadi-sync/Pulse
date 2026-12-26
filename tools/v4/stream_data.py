"""Parallel public data feed. Publish each token block only once completely written."""

import concurrent.futures as cf
import os

os.environ.setdefault("RAYON_NUM_THREADS", "4")
import threading
from pathlib import Path
import json

import numpy as np
from tokenizers import Tokenizer
from shards import PLAN, download
from corpus import parquet, split_id, pack


def main():
    tok = Tokenizer.from_file("tokenizer.json")
    lock = threading.Lock()
    seen = set()
    cache = Path("streams")
    cache.mkdir(exist_ok=True)

    def one(spec):
        name = spec["name"]
        if name == "daily":
            return
        try:
            path = download(spec, "cache")
            buf = []
            part = 0

            def write():
                nonlocal part
                file = cache / (name + "-%04d" % part)
                tokens = np.concatenate(buf)
                tokens.tofile(file.with_suffix(".part"))
                file.with_suffix(".part").replace(file.with_suffix(".u16"))
                print("ready", name, part, len(buf), len(tokens), flush=True)
                part += 1
                buf.clear()

            docs = []

            def process():
                for seq in pack(tok, docs):
                    if len(seq) > 5:
                        buf.append(seq)
                docs.clear()

            for row in parquet(path, spec["cap"]):
                key = split_id(row)
                if key % 101 == 0:
                    continue
                with lock:
                    if key in seen:
                        continue
                    seen.add(key)
                docs.append(row)
                if len(docs) == 256:
                    process()
                if len(buf) >= 4096:
                    write()
            if docs:
                process()
            if buf:
                write()
        except Exception as err:
            print("skipped", name, type(err).__name__, flush=True)

    order = [
        "nemo",
        "nmath",
        "mathqa",
        "hermes",
        "constraints",
        "magpie0",
        "essential",
        "finemath",
        "education",
        "magpie1",
        "rewrite",
        "code",
        "summaries",
        "magpie2",
        "cosmos",
        "magpie3",
    ]
    with cf.ThreadPoolExecutor(5) as ex:
        list(
            ex.map(
                one,
                sorted(
                    PLAN, key=lambda x: order.index(x["name"]) if x["name"] in order else len(order)
                ),
            )
        )
    print("Feed exhausted", flush=True)


if __name__ == "__main__":
    main()
