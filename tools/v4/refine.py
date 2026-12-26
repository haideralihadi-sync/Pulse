"""CPU-only assistant tuning from a verified Pulse snapshot. No network or private data."""

import argparse
import hashlib
import json
import math
import time
from pathlib import Path

import numpy as np
import torch
import torch.nn.functional as F

from model import T
from corpus import MASK
from restore import restore
from verify import validate_weights


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def rows(stream, size):
    n = (len(stream) - 1) // size
    return np.lib.stride_tricks.sliding_window_view(stream, size + 1)[::size][:n]


def prepare(batch, masked=True):
    data = torch.from_numpy(np.asarray(batch, dtype=np.int64))
    y = data[:, 1:].clone()
    if masked:
        y[y >= MASK] = -100
    else:
        y = y & (MASK - 1)
    return data[:, :-1] & (MASK - 1), y


def loss(model, x, y, reduction):
    # Omit the output matrix multiplication on context-only positions.
    z = model.table(x)
    for layer in model.blocks:
        z = layer(z, model.c[: x.shape[1]], model.s[: x.shape[1]])
    selected = y >= 0
    logits = F.linear(model.final(z[selected]), model.table.weight)
    return F.cross_entropy(logits, y[selected], reduction=reduction)


@torch.no_grad()
def evaluate(model, dev):
    total = 0.0
    targets = 0
    for x, y in dev:
        total += float(loss(model, x, y, "sum"))
        targets += int((y >= 0).sum())
    return round(total / targets, 6)


@torch.no_grad()
def reference(net):
    ids = [0, 2, 100, 200, 3]
    y = net(torch.tensor([ids]), last=True)[0]
    return dict(ids=ids, top=int(y.argmax()), logit=float(y.max()), logsumexp=float(y.logsumexp(0)))


def main(folder, seed_path, dest, steps, threads):
    torch.set_num_threads(threads)
    torch.set_num_interop_threads(1)
    torch.manual_seed(410)
    rng = np.random.default_rng(410)
    dest.mkdir(parents=True, exist_ok=True)
    meta = json.loads((folder / "report.json").read_text())
    if sha(seed_path) != meta["inputs"]["hashes"]["seed.npz"]:
        raise ValueError("Wrong training seed")
    seed = np.load(seed_path, allow_pickle=False)
    model = restore(folder / "Pulse4.bin", folder / "report.json")
    check = reference(model)
    if check["top"] != meta["probe"]["top"] or abs(check["logit"] - meta["probe"]["logit"]) > 0.002:
        raise ValueError("Wrong initial model")
    print("Restored", check, flush=True)
    model.requires_grad_(False)
    for layer in list(model.blocks)[-3:] + [model.final]:
        layer.requires_grad_(True)
    params = [w for w in model.parameters() if w.requires_grad]
    optimizer = torch.optim.AdamW(params, lr=0.0001, weight_decay=0.02, betas=(0.9, 0.95))
    pools = [rows(seed[k], 128) for k in ["teach", "chat"]]

    def samples(name, offset, count):
        a = rows(seed[name], T)[offset : offset + count]
        return [prepare(a[i : i + 4], name == "answer_valid") for i in range(0, count, 4)]

    dev = samples("answer_valid", 0, 16)
    record = dict(
        seed=410,
        trainable=sum(w.numel() for w in params),
        source_sha256=sha(folder / "Pulse4.bin"),
        source_device=meta["device"],
        pytorch=str(torch.__version__),
        device="cpu",
        stage="assistant-only, last three blocks and final norm",
        history=[],
    )
    start = time.monotonic()
    best = math.inf
    targets = 0
    used = [0, 0]

    def checkpoint(step):
        nonlocal best
        val = evaluate(model, dev)
        if not math.isfinite(val):
            raise ValueError("Unstable loss")
        metric = dict(
            step=step,
            seconds=round(time.monotonic() - start, 2),
            tokens=sum(used),
            targets=targets,
            teach=used[0],
            chat=used[1],
            answer_loss=val,
        )
        print(metric, flush=True)
        record["history"].append(metric)
        if val < best:
            # Plain numerical arrays, without any deserializable code.
            np.savez(dest / "selected.npz", *[p.detach().numpy() for p in params])
            record["selected"] = metric
            best = val
        (dest / "local.json").write_text(json.dumps(record, indent=2) + "\n")

    checkpoint(0)
    for i in range(steps):
        choices = []
        for _ in range(4):
            index = int(rng.random() > 0.60)
            pool = pools[index]
            row = pool[rng.integers(len(pool))]
            if (row[1:] < MASK).any():
                choices.append(row)
                used[index] += 128
        if choices:
            x, y = prepare(np.stack(choices))
            targets += int((y >= 0).sum())
            rate = (
                0.00012 * min(1.0, (i + 1) / 20) * (0.2 + 0.8 * (1 + math.cos(math.pi * i / steps)) / 2)
            )
            optimizer.param_groups[0]["lr"] = rate
            optimizer.zero_grad(set_to_none=True)
            value = loss(model, x, y, "mean")
            value.backward()
            torch.nn.utils.clip_grad_norm_(params, 1.0)
            optimizer.step()
        if i + 1 in (8, 32, steps) or (i + 1) % 80 == 0:
            checkpoint(i + 1)
    with np.load(dest / "selected.npz", allow_pickle=False) as weights, torch.no_grad():
        for i, p in enumerate(params):
            p.copy_(torch.from_numpy(weights["arr_%d" % i]))
    record["initial_metrics"] = meta["deployed"]
    record["starting_export"] = meta["exports"]["Pulse4.bin"]
    meta["local"] = record
    meta["exports"] = {}
    for name, quantized in [("Pulse4.fp16", False), ("Pulse4.bin", True)]:
        file = dest / name
        model.export(file, quantized)
        meta["exports"][name] = dict(bytes=file.stat().st_size, sha256=sha(file))
    validate_weights((dest / "Pulse4.bin").read_bytes())
    meta["probe"] = reference(model)
    meta["local"]["selected_quantized_answer_loss"] = evaluate(model, dev)
    print("Quantized validation", meta["local"]["selected_quantized_answer_loss"], flush=True)
    for key, offset, count in [("deployed", 0, 96), ("test", 112, 128)]:
        meta[key] = {}
        for corpus, metric in [("answer_valid", "answer_loss"), ("valid", "loss")]:
            meta[key][metric] = evaluate(model, samples(corpus, offset, count))
            print(key, metric, meta[key][metric], flush=True)
    meta.pop("loss", None)
    meta.pop("backup", None)
    record["elapsed"] = round(time.monotonic() - start, 2)
    (dest / "report.json").write_text(json.dumps(meta, indent=2, allow_nan=False) + "\n")
    print("Verified local export", meta["exports"], flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("snapshot", type=Path)
    parser.add_argument("--seed", type=Path, default=Path("build/v4/seed.npz"))
    parser.add_argument("--out", type=Path, default=Path("build/v4/refined"))
    parser.add_argument("--steps", type=int, default=400)
    parser.add_argument("--threads", type=int, default=6)
    args = parser.parse_args()
    main(args.snapshot, args.seed, args.out, args.steps, args.threads)
