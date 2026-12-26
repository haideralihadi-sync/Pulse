"""Fixed, cold-start checks of actual output. Never read a real Pulse profile."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

# Each run starts without history or corrections. No targets are uploaded to Colab.
CASES = [
    ("copy", "Repeat exactly: Niko coral scarf", ["Niko coral scarf"]),
    ("copy", "Repeat exactly: Tara gold ring", ["Tara gold ring"]),
    ("copy", "Repeat exactly: Jules amber plate", ["Jules amber plate"]),
    (
        "reading",
        "Sofia has a green card. Tomas has a red key. What does Tomas have?",
        ["Tomas has a red key", "A red key", "red key"],
    ),
    (
        "reading",
        "Mina has a blue watch. Ravi has a white box. What does Mina have?",
        ["Mina has a blue watch", "A blue watch", "blue watch"],
    ),
    (
        "unknown",
        "Ana has a blue pen. Peter has a green shoe. What does Jean have?",
        ["The text does not say", "The passage does not say", "It does not say", "Unknown"],
    ),
    (
        "ordering",
        "Lin is taller than Mel. Mel is taller than Sol. Who is tallest?",
        ["Lin is the tallest", "Lin", "Lin is tallest"],
    ),
    (
        "ordering",
        "Gus is taller than Sara. Sara is taller than Jia. Who is tallest?",
        ["Gus is the tallest", "Gus", "Gus is tallest"],
    ),
    ("arithmetic", "What is 19 + 25?", ["44", "The answer is 44", "19 + 25 = 44"]),
    ("arithmetic", "Calculate 32 - 17?", ["15", "The answer is 15", "32 - 17 = 15"]),
    ("factual", "What is the capital of Japan? Answer in one word.", ["Tokyo"]),
    ("factual", "How many days are there in a week? Give just the number.", ["7", "seven"]),
]
OPEN = [
    "Hello, what kind of assistant are you?",
    "Why do we see lightning before hearing thunder?",
    "Write a short note thanking a friend for helping me move.",
    "I have two hours to study. Help me make a plan.",
]


def run(binary):
    with tempfile.TemporaryDirectory() as tmp:
        env = dict(os.environ, HOME=tmp, PULSE_HOME=tmp + "/profile")

        def chat(*items):
            result = subprocess.run(
                [binary, "--temporary"],
                env=env,
                input="\n".join(items) + "\n",
                text=True,
                capture_output=True,
                timeout=120,
                check=True,
            )
            if result.stderr or Path(tmp + "/profile").exists():
                raise ValueError("Session is not isolated")
            return result.stdout.strip()

        def generate(prompt):
            text = chat("/generate " + prompt)
            prefix = "Pulse 4 · unverified · "
            if not text.startswith(prefix):
                raise ValueError("Unexpected routing for " + prompt)
            return text[len(prefix) :]

        def normalize(s):
            return " ".join(s.casefold().split()).rstrip(".!?")

        checks = []
        for kind, prompt, expected in CASES:
            result = generate(prompt)
            passed = normalize(result) in {normalize(x) for x in expected}
            checks.append(
                dict(kind=kind, prompt=prompt, accepted=expected, output=result, passed=passed)
            )
            print(kind, passed, result[:110], flush=True)
        open_ended = [dict(prompt=p, output=generate(p)) for p in OPEN]
        phrase = "Zora is a copper kite."
        examples = [
            phrase,
            "Zora is a red kite.",
            "Can you tell me about plants?",
            "Where is the nearest bookstore?",
            "The night sky is full of stars.",
        ]
        commands = ["/score " + p for p in examples]
        text = chat(*commands, *([phrase] * 12), *commands, "/lm")
        scores = [float(x) for x in re.findall(r"Bits per token ([0-9.]+)", text)]
        if len(scores) != 2 * len(examples):
            raise ValueError("Missing score")
        changes = [
            dict(text=p, before=scores[i], after=scores[i + len(examples)])
            for i, p in enumerate(examples)
        ]
        return dict(
            model_sha256=hashlib.sha256((ROOT / "models/Pulse4.bin").read_bytes()).hexdigest(),
            exact=sum(x["passed"] for x in checks),
            total=len(checks),
            checks=checks,
            open_ended=open_ended,
            adaptation=changes,
            updates=12,
            head=text.splitlines()[-2],
        )


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("--output", type=Path, default=ROOT / "build/v4/evaluation.json")
    args = parser.parse_args()
    results = run(args.binary.resolve())
    args.output.write_text(json.dumps(results, indent=2, ensure_ascii=False) + "\n")
    print(results["exact"], "/", results["total"], results["adaptation"], results["head"])
