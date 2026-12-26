"""Select a quantized weight interpolation on development data only, with retention limits."""

import argparse, copy, json, math
from pathlib import Path
import torch
import numpy as np
from refine import sha, reference, evaluate, prepare
from restore import restore
from release_base import release
from verify import validate_weights
from continue_train import SKILLS, objective, publish

ROOT = Path(__file__).resolve().parents[2]


def select(metrics):
    # Limit regression on both generic text and replies even if skill loss improves.
    base = metrics[0]["loss"]
    eligible = [
        m
        for m in metrics
        if all(m["loss"][key] <= base[key] * 1.03 for key in ["valid", "answer_valid"])
    ]
    return min(eligible, key=lambda m: m["objective"])


@torch.no_grad()
def balance(snapshot, archive, dest):
    torch.set_num_threads(6)
    torch.set_num_interop_threads(1)
    meta = json.loads((snapshot / "report.json").read_text())
    original = release()
    if (
        sha(archive) != meta["curriculum_sha256"]
        or sha(original / "Pulse4.bin") != meta["base_sha256"]
    ):
        raise ValueError("Inputs differ from training")
    base = restore(original / "Pulse4.bin", original / "Pulse4.json")
    base.enable_residuals()
    new = restore(snapshot / "Pulse4.bin", snapshot / "report.json")
    dest.mkdir(parents=True, exist_ok=False)
    checks = {}
    with np.load(archive, allow_pickle=False) as arr:
        for k in SKILLS + ["public", "answer_valid", "valid"]:
            stream = arr[k if k in ("valid", "answer_valid") else "dev_" + k]
            n = 32 if k in ("valid", "answer_valid", "public") else 64
            checks[k] = [prepare(stream[i : i + 4], k != "valid") for i in range(0, n, 4)]
    metrics = []
    for mix in (0.0, 0.6, 0.75, 0.875, 1.0):
        model = copy.deepcopy(base)
        for w, trained in zip(model.ordered(), new.ordered()):
            w.lerp_(trained, mix)
        path = dest / ("mix-%g.bin" % mix)
        model.export(path, True)
        validate_weights(path.read_bytes())
        losses = {k: evaluate(model, stream) for k, stream in checks.items()}
        item = dict(
            mix=mix,
            objective=round(objective(losses), 6),
            loss=losses,
            probe=reference(model),
            sha256=sha(path),
        )
        if not math.isfinite(item["objective"]):
            raise ValueError("Invalid losses")
        metrics.append(item)
        print(mix, item["objective"], losses, flush=True)
        publish(dest / "metrics.json", metrics)
    result = select(metrics)
    if not result["mix"]:
        raise ValueError("Keep original model")
    source = dest / ("mix-%g.bin" % result["mix"])
    output = dest / "Pulse4.bin"
    source.replace(output)
    meta.update(
        interpolation=dict(
            source=meta["exports"],
            source_metrics=meta["selected"],
            candidates=metrics,
            rule="minimum development objective with at most 3% loss increase on either original stream",
        ),
        selected=dict(
            step=meta["selected"]["step"],
            mix=result["mix"],
            loss=result["loss"],
            objective=result["objective"],
        ),
        exports={"Pulse4.bin": dict(sha256=sha(output), bytes=output.stat().st_size)},
        probe=result["probe"],
    )
    publish(dest / "report.json", meta)
    print("Selected", result["mix"], sha(output), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("snapshot", type=Path)
    parser.add_argument("dest", type=Path)
    parser.add_argument("--archive", type=Path, default=ROOT / "build/reason/curriculum.npz")
    args = parser.parse_args()
    balance(args.snapshot, args.archive, args.dest)
