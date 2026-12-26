"""Score an exported continuation on the original held-out streams and ablate its skips."""

import argparse, json
from pathlib import Path
import numpy as np
import torch
from restore import restore
from refine import prepare, rows, evaluate, reference, sha
from model import T
from verify import validate_weights

ROOT = Path(__file__).resolve().parents[2]


def audit(snapshot, seed_path):
    torch.set_num_threads(6)
    torch.set_num_interop_threads(1)
    meta = json.loads((snapshot / "report.json").read_text())
    original = json.loads((ROOT / "models/Pulse4.json").read_text())
    if sha(seed_path) != original["inputs"]["hashes"]["seed.npz"]:
        raise ValueError("Wrong seed")
    path = snapshot / "Pulse4.bin"
    validate_weights(path.read_bytes())
    net = restore(path, snapshot / "report.json")
    check = reference(net)
    if any(abs(check[k] - meta["probe"][k]) > 0.002 for k in ("top", "logit", "logsumexp")):
        raise ValueError("Restored probe differs from GPU")
    record = {
        "weights": sha(path),
        "seed": sha(seed_path),
        "probe": check,
        "windows": [112, 240],
        "torch": str(torch.__version__),
        "test": {},
        "ablated": {},
    }
    with np.load(seed_path, allow_pickle=False) as seed, torch.no_grad():
        test = {}
        for k, name in [("answer_valid", "answer_loss"), ("valid", "loss")]:
            a = rows(seed[k], T)[112:240]
            if len(a) != 128:
                raise ValueError("Missing test rows")
            test[name] = [prepare(a[i : i + 4], k == "answer_valid") for i in range(0, len(a), 4)]
        record["bridge_rms"] = [float(w.square().mean().sqrt()) for w in net.bridges]
        for label in ["test", "ablated"]:
            if label == "ablated":
                for w in net.bridges:
                    w.zero_()
            for metric, stream in test.items():
                record[label][metric] = evaluate(net, stream)
                print(label, metric, record[label][metric], flush=True)
            (snapshot / "audit.json").write_text(
                json.dumps(record, indent=2, allow_nan=False) + "\n"
            )


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("snapshot", type=Path)
    parser.add_argument("--seed", type=Path, default=ROOT / "build/v4/seed.npz")
    args = parser.parse_args()
    audit(args.snapshot, args.seed)
