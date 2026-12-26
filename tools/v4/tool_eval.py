"""Score only the stress cases supported by the calculator or strict-order solver."""

import argparse
import hashlib
import json
import subprocess
from pathlib import Path
from transfer_eval import stress


def evaluate(binary):
    rows = []
    for kind, question, expected in stress():
        if kind not in ("three_digit", "longer_chain"):
            continue
        cp = subprocess.run(
            [binary, "--temporary"],
            input="/solve " + question + "\n/why\n",
            text=True,
            timeout=30,
            check=True,
            capture_output=True,
        )
        if cp.stderr:
            raise ValueError(cp.stderr)
        answer, _, why = cp.stdout.strip().partition("\n")
        if kind == "three_digit":
            passed = answer == expected and "calculator" in why.lower()
        else:
            passed = (
                answer.startswith(expected[0] + " is the tallest among 4 ")
                and len(why.splitlines()) == 3
                and all(line.startswith("#") for line in why.splitlines())
            )
        rows.append(dict(kind=kind, question=question, answer=answer, evidence=why, passed=passed))
    return dict(
        binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
        passed=sum(r["passed"] for r in rows),
        total=len(rows),
        checks=rows,
    )


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("binary", type=Path)
    ap.add_argument("output", type=Path)
    args = ap.parse_args()
    result = evaluate(args.binary.resolve())
    print("Tool-assisted stress subset", result["passed"], "/", result["total"])
    args.output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n")
