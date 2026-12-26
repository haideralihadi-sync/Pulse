"""Value residual continuation. Start with the checked release, never a personal profile."""

from collections import Counter
import argparse, copy, json, math, time, random
from pathlib import Path
import torch
import numpy as np
import torch.nn.functional as F
from corpus import MASK, PAD, digest
from restore import restore
from verify import validate_weights

SKILLS = ["math", "order", "binding", "copy", "dialogue", "reasoning", "writing"]
PRIORS = [2.5, 1.3, 1.5, 0.55, 0.8, 1.3, 0.65]


def publish(path, data):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(data, indent=2, allow_nan=False) + "\n")
    tmp.replace(path)


def priorities(dev):
    # Keep all tasks represented. Difficult skills can receive up to 4x their floor.
    return [round(p * (0.25 + 0.75 * min(1.0, dev[k])), 5) for k, p in zip(SKILLS, PRIORS)]


def objective(dev):
    return (
        sum(dev[k] for k in SKILLS) / len(SKILLS)
        + 0.65 * dev["public"]
        + 0.7 * dev["answer_valid"]
        + 0.35 * dev["valid"]
    )


def batch(data, device, masked=True):
    x = torch.as_tensor(data.astype(np.int64), device=device)
    target = x[:, 1:].clone()
    if masked:
        target[target >= MASK] = -100
    else:
        target &= MASK - 1
    return x[:, :-1] & (MASK - 1), target


@torch.no_grad()
def probe(model):
    ids = [0, 2, 100, 200, 3]
    y = model(torch.tensor([ids], device=model.table.weight.device), last=True)[0]
    return dict(ids=ids, top=int(y.argmax()), logit=float(y.max()), logsumexp=float(y.logsumexp(0)))


def run(root, seconds, steps, smoke):
    torch.set_num_threads(4)
    start = time.monotonic()
    torch.manual_seed(7302)
    rng = random.Random(7302)
    gen = np.random.default_rng(7302)
    device = "cpu" if smoke else "cuda"
    base = root / "Pulse4.bin"
    archive = root / "curriculum.npz"
    model = restore(base, root / "Pulse4.json")
    model.enable_residuals()
    model.to(device)
    gpu = "cpu" if smoke else torch.cuda.get_device_name()
    precision = torch.bfloat16 if not smoke and torch.cuda.is_bf16_supported() else torch.float16
    # Keep reference probes in FP32, including on Ampere GPUs.
    torch.backends.cuda.matmul.allow_tf32 = False
    scaler = (
        None
        if smoke
        else torch.amp.GradScaler("cuda", enabled=precision == torch.float16, init_scale=1024.0)
    )
    pools = dict(np.load(archive, allow_pickle=False))
    groups = [
        dict(params=list(model.bridges), peak=0.002, weight_decay=0.0),
        dict(params=[model.table.weight], peak=0.000035, weight_decay=0.01),
        dict(
            params=list(model.blocks.parameters()) + list(model.final.parameters()),
            peak=0.000125,
            weight_decay=0.03,
        ),
    ]
    opt = torch.optim.AdamW(groups, betas=(0.9, 0.95), fused=not smoke)
    dev = {}
    for k in SKILLS + ["public", "answer_valid", "valid"]:
        stream = k if k in ("valid", "answer_valid") else "dev_" + k
        rows = pools[stream]
        n = 2 if smoke else min(len(rows), 96 if stream == k else 128)
        dev[k] = [
            batch(part, device, k != "valid")
            for part in np.array_split(rows[gen.permutation(len(rows))[:n]], math.ceil(n / 8))
        ]

    def autocast():
        return torch.autocast(device, enabled=not smoke, dtype=precision)

    @torch.no_grad()
    def evaluate(m):
        results = {}
        with autocast():
            for k, batches in dev.items():
                total = targets = 0
                for x, y in batches:
                    out = m(x)
                    total += F.cross_entropy(out.flatten(0, 1), y.reshape(-1), reduction="sum")
                    targets += (y >= 0).sum()
                results[k] = round(float(total / targets), 6)
        if not math.isfinite(objective(results)):
            raise ValueError("Nonfinite validation loss")
        return results

    info = dict(
        device=gpu,
        torch=str(torch.__version__),
        seed=7302,
        base_sha256=digest(base.read_bytes()),
        curriculum_sha256=digest(archive.read_bytes()),
        training_rows={k: len(pools[k]) for k in SKILLS + ["public"]},
        history=[],
        architecture="first-layer value residuals, 11 x 512 learned scales",
        parameters=sum(p.numel() for p in model.parameters()),
    )
    used = Counter()
    targets = Counter()
    examples = Counter()
    step = 0
    best = None
    backup = None
    elapsed = lambda: round(time.monotonic() - start, 2)

    def status(done=False):
        publish(
            root / "progress.json",
            dict(
                step=step,
                seconds=elapsed(),
                best=best,
                backup=backup,
                tokens=sum(used.values()),
                targets=sum(targets.values()),
                done=done,
            ),
        )

    @torch.no_grad()
    def checkpoint():
        nonlocal best, backup
        dev_loss = evaluate(model)
        item = dict(
            step=step, seconds=elapsed(), loss=dev_loss, objective=round(objective(dev_loss), 6)
        )
        info["history"].append(item)
        print(item, flush=True)
        if step and (best is None or item["objective"] < best["objective"]):
            candidate = copy.deepcopy(model)
            path = root / ("snapshot-%d" % step)
            path.mkdir()
            file = path / "Pulse4.bin"
            candidate.export(file, True)
            scored = evaluate(candidate)
            if best is None or objective(scored) < best["objective"]:
                data = file.read_bytes()
                validate_weights(data)
                best = dict(step=step, objective=round(objective(scored), 6), loss=scored)
                parts = [data[i : i + 4000000] for i in range(0, len(data), 4000000)]
                for i, part in enumerate(parts):
                    (path / ("part-%02d" % i)).write_bytes(part)
                report = dict(
                    info,
                    selected=best,
                    probe=probe(candidate),
                    tokens=dict(used),
                    targets=dict(targets),
                    examples=dict(examples),
                    exports={
                        "Pulse4.bin": dict(bytes=len(data), sha256=digest(data), parts=len(parts))
                    },
                )
                publish(path / "report.json", report)
                backup = step
        status()
        return priorities(dev_loss)

    weights = checkpoint()
    last_eval = last_status = elapsed()
    while step < steps and elapsed() < seconds:
        fraction = min(1, max(step / steps, elapsed() / seconds))
        task = "public" if rng.random() < 0.40 else rng.choices(SKILLS, weights)[0]
        rows = pools[task]
        size = 2 if smoke else min(160, (8192 if "A100" in gpu else 4096) // (rows.shape[1] - 1))
        indices = gen.integers(len(rows), size=size)
        data = rows[indices]
        n = 1 + int(np.max(np.count_nonzero(data != (PAD | MASK), axis=1)))
        data = data[:, : min(data.shape[1], ((n + 7) // 8) * 8 + 1)]
        x, y = batch(data, device)
        for group in opt.param_groups:
            group["lr"] = (
                group["peak"]
                * min(1.0, (step + 1) / 100)
                * (0.12 + 0.88 * (1 + math.cos(math.pi * fraction)) / 2)
            )
        opt.zero_grad(set_to_none=True)
        with autocast():
            z = model.features(x)
            mask = y >= 0
            logits = F.linear(model.final(z[mask]), model.table.weight)
            loss = F.cross_entropy(logits, y[mask])
        if scaler is None:
            loss.backward()
        else:
            scaler.scale(loss).backward()
            scaler.unscale_(opt)
        torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0, error_if_nonfinite=smoke)
        if scaler is None:
            opt.step()
        else:
            scaler.step(opt)
            scaler.update()
        used[task] += int(np.count_nonzero(data[:, 1:] != (PAD | MASK)))
        targets[task] += int(np.count_nonzero(data[:, 1:] < MASK))
        examples[task] += size
        step += 1
        if step in (100, 500, 1500) or elapsed() - last_eval > 110 or step == steps:
            weights = checkpoint()
            last_eval = elapsed()
        if elapsed() - last_status > 15:
            status()
            last_status = elapsed()
    if step != info["history"][-1]["step"]:
        checkpoint()
    if not backup:
        raise ValueError("No candidate")
    publish(root / "history.json", dict(info, total_steps=step, elapsed=elapsed(), best=best))
    status(True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--seconds", type=int, default=1200)
    parser.add_argument("--steps", type=int, default=8000)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--root", type=Path, default=Path("."))
    a = parser.parse_args()
    run(a.root, min(a.seconds, 1500), a.steps, a.smoke)
