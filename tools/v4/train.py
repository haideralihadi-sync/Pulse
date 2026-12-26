"""Run one timed CUDA experiment in a fresh directory containing the Pulse 4 seed."""

import hashlib
import json
import math
import os
from pathlib import Path
import random
import subprocess
import sys
import time
from collections import Counter
import numpy as np
import torch
import torch.nn.functional as F
from model import Pulse, D, L, H, M, T, V
from corpus import MASK
from shards import PLAN


def publish(name, data):
    tmp = Path(name + ".tmp")
    tmp.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
    tmp.replace(name)


def sha(file):
    return hashlib.sha256(Path(file).read_bytes()).hexdigest()


def windows(a):
    n = (len(a) - 1) // T
    return np.lib.stride_tricks.sliding_window_view(a, T + 1)[::T][:n]


class Mixture:
    """Shuffle windows within sources. Prefer unseen data before replay."""

    def __init__(self, seed):
        self.rows = {}
        self.used = Counter()
        self.unique = Counter()
        self.supervised = Counter()
        self.chats = {s["name"] for s in PLAN if s["kind"] == "chat"} | {"chat", "teach"}
        self.pools = {}
        for name in ("teach", "chat", "base"):
            self.add(name, seed[name])

    def add(self, name, a):
        rows = windows(a)
        self.rows[name] = rows
        order = np.random.permutation(len(rows))
        self.pools[name] = [order, 0]

    def refresh(self):
        for path in sorted(Path("streams").glob("*.u16")):
            if path.stem not in self.rows and path.stat().st_size > 2 * T:
                self.add(path.stem, np.memmap(path, dtype="<u2", mode="r"))

    def sample(self, batch, sft):
        mix = np.empty((batch, T + 1), np.int64)
        for start in range(0, batch, 4):
            n = min(4, batch - start)
            chat = random.random() < (1.0 if sft else 0.55)
            if random.random() < (0.22 if sft else 0.07):
                key = "teach"
            else:
                keys = [k for k in self.rows if (k.split("-")[0] in self.chats) == chat]
                weights = [len(self.rows[k]) - self.unique[k] for k in keys]
                if not sum(weights):
                    weights = [len(self.rows[k]) for k in keys]
                key = random.choices(keys, weights=weights)[0]
            order, pos = self.pools[key]
            ids = order[pos : pos + n].copy()
            if len(ids) < n:
                np.random.shuffle(order)
                pos = (n - len(ids)) % len(order)
                ids = np.concatenate((ids, np.resize(order, n - len(ids))))
            else:
                pos += n
            self.pools[key][1] = pos
            self.unique[key] = min(self.unique[key] + n, len(order))
            source = key.split("-")[0]
            self.used[source] += n * T
            sample = self.rows[key][ids]
            mix[start : start + n] = sample
            self.supervised[source] += int(np.count_nonzero(sample[:, 1:] < MASK)) if sft else n * T
        return pair(mix, sft)


def pair(rows, masked):
    x = rows[:, :-1] & 0x7FFF
    y = rows[:, 1:].astype(np.int64)
    if masked:
        y[y >= MASK] = -100
    else:
        y &= 0x7FFF
    if not np.any(y >= 0):
        raise ValueError("No training targets")
    return torch.from_numpy(np.stack([x, y])).long().to("cuda", non_blocking=True)


def chunks(path):
    raw = path.read_bytes()
    parts = [raw[i : i + (4 << 20)] for i in range(0, len(raw), 4 << 20)]
    for i, part in enumerate(parts):
        Path(str(path) + ".%02d" % i).write_bytes(part)
    return dict(bytes=len(raw), sha256=sha(path), parts=len(parts))


@torch.no_grad()
def probe(model):
    torch.backends.cuda.matmul.allow_tf32 = False
    ids = [0, 2, 100, 200, 3]
    logits = model(torch.tensor([ids], device="cuda"), last=True)[0].float()
    return dict(
        ids=ids,
        top=int(logits.argmax()),
        logit=float(logits.max()),
        logsumexp=float(logits.logsumexp(0)),
    )


def main():
    seed_info = json.loads(Path("seed.json").read_text())
    for f in ("tokenizer.json", "seed.npz"):
        if sha(f) != seed_info["hashes"][f]:
            raise ValueError("Wrong seed")
    # Persist the wall clock budget across interruptions and retries on this machine.
    if not Path("started").exists():
        Path("started").write_text(str(time.monotonic()))
    start = float(Path("started").read_text())
    elapsed = lambda: time.monotonic() - start
    seconds = min(1740, int(os.environ.get("PULSE_SECONDS", "1740")))
    if elapsed() >= seconds:
        raise RuntimeError("Budget ended")
    feed = None
    if not Path("feed.log").exists():
        feed = subprocess.Popen(
            [sys.executable, "-u", "stream_data.py"],
            stdout=open("feed.log", "w"),
            stderr=subprocess.STDOUT,
        )
    torch.manual_seed(401)
    random.seed(401)
    np.random.seed(401)
    gpu = torch.cuda.get_device_name(0)
    batch = 48 if "A100" in gpu else 24 if "L4" in gpu else 12
    dtype = torch.bfloat16 if torch.cuda.is_bf16_supported() else torch.float16
    scaler = torch.amp.GradScaler("cuda", enabled=dtype == torch.float16, init_scale=2048.0)
    torch.set_num_threads(2)
    model = Pulse().cuda()
    groups = [
        {
            "params": [w for w in model.parameters() if w.ndim == d],
            "weight_decay": 0.08 if d == 2 else 0.0,
        }
        for d in (1, 2)
    ]
    optimizer = torch.optim.AdamW(groups, lr=0.001, betas=(0.9, 0.95), fused=True)
    seed = np.load("seed.npz", allow_pickle=False)
    data = Mixture(seed)
    dev = [
        pair(windows(seed[name])[:96].copy(), name == "answer_valid")
        for name in ["valid", "answer_valid"]
    ]
    info = dict(
        version="4.0.0",
        device=gpu,
        precision=str(dtype),
        batch=batch,
        seed=401,
        parameters=sum(w.numel() for w in model.parameters()),
        dimensions=[V, D, L, H, M, T],
        history=[],
    )
    print(gpu, info["parameters"], flush=True)

    @torch.no_grad()
    def evaluate(network=model, windows_to_test=dev):
        result = []
        for sample in windows_to_test:
            total = torch.zeros((), device="cuda")
            with torch.autocast("cuda", dtype=dtype):
                for x, y in sample.split(8, dim=1):
                    total += F.cross_entropy(network(x).flatten(0, 1), y.reshape(-1), reduction="sum")
            result.append(round(float(total / (sample[1] >= 0).sum()), 6))
        return dict(loss=result[0], answer_loss=result[1])

    best = math.inf

    def checkpoint(step):
        nonlocal best
        metrics = evaluate()
        metrics.update(step=step, seconds=round(elapsed(), 2))
        if not math.isfinite(metrics["loss"] + metrics["answer_loss"]):
            raise ValueError("Unstable training")
        info["history"].append(metrics)
        if step and metrics["answer_loss"] < best:
            torch.save(model.state_dict(), "best.tmp")
            Path("best.tmp").replace("best.pt")
            best = metrics["answer_loss"]
            info["best"] = metrics
            info["best_sources"] = dict(data.used)
            info["best_targets"] = dict(data.supervised)
        print(metrics, flush=True)

    checkpoint(0)
    step = 0
    last_eval = last_report = elapsed()
    last_backup = -120
    static = torch.empty((2, batch, T), dtype=torch.long, device="cuda")
    graph = None

    def backward():
        optimizer.zero_grad(set_to_none=True)
        with torch.autocast("cuda", dtype=dtype):
            loss = F.cross_entropy(model(static[0]).flatten(0, 1), static[1].reshape(-1))
        scaler.scale(loss).backward()
        return loss

    while elapsed() < seconds:
        frac = elapsed() / seconds
        if step % 100 == 0:
            data.refresh()
        if step == 0:
            info["initialization_seconds"] = round(elapsed(), 3)
        sft = frac >= 0.78
        if sft and "sft_start" not in info:
            info["sft_start"] = step
        static.copy_(data.sample(batch, sft))
        lr = (
            0.0012
            * min(1.0, (step + 1) / 140)
            * (0.065 + 0.935 * (1 + math.cos(math.pi * max(0.0, frac - 0.05) / 0.95)) / 2)
        )
        for group in optimizer.param_groups:
            group["lr"] = lr
        if step == 12 and dtype == torch.bfloat16:
            # Capture the fixed-shape forward/backward only. LR and AdamW remain eager.
            del loss
            torch.cuda.synchronize()
            graph = torch.cuda.CUDAGraph()
            with torch.cuda.graph(graph, stream=torch.cuda.current_stream()):
                loss = backward()
        if graph is None:
            loss = backward()
        else:
            graph.replay()
        scaler.unscale_(optimizer)
        torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
        scaler.step(optimizer)
        scaler.update()
        step += 1
        if step % 8 == 0:
            torch.cuda.synchronize()
        if step == 40 or elapsed() - last_eval >= 95:
            checkpoint(step)
            last_eval = elapsed()
            if last_eval - last_backup >= 210 and last_eval < seconds - 60:
                # Never perturb optimizer parameters or the captured training graph.
                with torch.random.fork_rng(devices=[0]):
                    backup = Pulse().cuda()
                    backup.load_state_dict(model.state_dict())
                    dest = Path("snapshot-%d" % step)
                    dest.mkdir()
                    backup.export(dest / "Pulse4.bin", True)
                    stats = dict(
                        info,
                        step=step,
                        seconds=last_eval,
                        tokens=sum(data.used.values()),
                        sources=dict(data.used),
                        targets=dict(data.supervised),
                        inputs=seed_info,
                        deployed=evaluate(backup),
                        probe=probe(backup),
                        exports={"Pulse4.bin": chunks(dest / "Pulse4.bin")},
                    )
                    del backup
                    publish(str(dest / "report.json"), stats)
                    info["backup"] = step
                    last_backup = last_eval
        if step in (1, 16, 40) or elapsed() - last_report > 15:
            info.update(
                step=step,
                seconds=round(elapsed(), 2),
                loss=round(float(loss.detach()), 4),
                tokens=sum(data.used.values()),
                sources=dict(data.used),
                targets=dict(data.supervised),
                available_windows=sum(map(len, data.rows.values())),
            )
            publish("progress.json", info)
            last_report = elapsed()
    if feed and feed.poll() is None:
        feed.terminate()
    checkpoint(step)
    info.update(
        step=step,
        seconds=round(elapsed(), 2),
        tokens=sum(data.used.values()),
        sources=dict(data.used),
        targets=dict(data.supervised),
        available_windows=sum(map(len, data.rows.values())),
    )
    info.pop("loss", None)
    model.load_state_dict(torch.load("best.pt", map_location="cuda", weights_only=True))
    model.export("Pulse4.fp16", False)
    model.export("Pulse4.bin", True)
    info["deployed"] = evaluate()
    info["probe"] = probe(model)
    # Leave a full window gap after validation to avoid any shared target tokens.
    unseen = [
        pair(windows(seed[k])[112:240].copy(), k == "answer_valid") for k in ("valid", "answer_valid")
    ]
    info["test"] = evaluate(model, unseen)
    info["exports"] = {}
    for name in ("Pulse4.bin", "Pulse4.fp16"):
        info["exports"][name] = chunks(Path(name))
    info["inputs"] = seed_info
    info["elapsed"] = round(elapsed(), 2)
    publish("report.json", info)
    print("Verified export", info["exports"], flush=True)


if __name__ == "__main__":
    # Keep the autograd warm-up and capture on the very same non-default stream.
    with torch.cuda.stream(torch.cuda.Stream()):
        main()
