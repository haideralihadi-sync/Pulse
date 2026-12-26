"""Assemble an isolated terminal build from a continuation. No changes to the installed profile."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil
from release_base import release
from verify import verify, validate_weights, L, D

ROOT = Path(__file__).resolve().parents[2]


def stage(snapshot, dest, ablate=False):
    directory = release()
    base = verify(directory)
    report = json.loads((snapshot / "report.json").read_text())
    raw = (snapshot / "Pulse4.bin").read_bytes()
    digest = hashlib.sha256(raw).hexdigest()
    if (
        report["base_sha256"] != base
        or report["exports"]["Pulse4.bin"]["sha256"] != digest
        or raw[:4] != b"PVR4"
    ):
        raise ValueError("Not a continuation of this release")
    validate_weights(raw)
    meta = json.loads((directory / "Pulse4.json").read_text())
    # Baseline metrics stay with the baseline. Only the new export can be distributed here.
    record = {
        k: meta[k]
        for k in (
            "version",
            "dimensions",
            "inputs",
            "step",
            "tokens",
            "sources",
            "batch",
            "history",
        )
    }
    record.update(
        parameters=report["parameters"],
        exports=report["exports"],
        probe=report["probe"],
        continuation=report,
        baseline_cpu=meta["local"],
        pretraining_note="Top-level steps, sources, history and tokens describe V4 pretraining only. See continuation for new training and selection.",
        device=report["device"],
        deployed={
            "loss": report["selected"]["loss"]["valid"],
            "answer_loss": report["selected"]["loss"]["answer_valid"],
        },
    )
    if ablate:
        n = (L - 1) * D * 4
        raw = raw[:-n] + bytes(n)
        record["ablation"] = "all value skips set to zero"
        record["exports"] = {
            "Pulse4.bin": dict(bytes=len(raw), sha256=hashlib.sha256(raw).hexdigest())
        }
        record.pop("probe")
    dest.mkdir(parents=True, exist_ok=False)
    for name in ("tools", "include", "src", "models", "tests", "web"):
        shutil.copytree(
            ROOT / name,
            dest / name,
            ignore=shutil.ignore_patterns("__pycache__", "Pulse4.bin", "Pulse4-eval.json"),
        )
    shutil.copyfile(ROOT / "Makefile", dest / "Makefile")
    path = dest / "models"
    (path / "Pulse4.bin").write_bytes(raw)
    (path / "Pulse4.json").write_text(json.dumps(record, indent=2, allow_nan=False) + "\n")
    print("Verified staged model", verify(path))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("snapshot", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--ablate", action="store_true")
    args = parser.parse_args()
    stage(args.snapshot, args.destination, args.ablate)
