"""Fixed transfer tasks, defined before the continuation experiment. Never sent to Colab."""

from pathlib import Path
import argparse, hashlib, json, os, subprocess, tempfile
from collections import Counter


def cases():
    for a, b in [(26, 37), (78, 49), (51, 26), (63, 19), (92, 17), (45, 16), (25, 65), (81, 14)]:
        yield "addition", f"Add {a} and {b}.", str(a + b)
        yield "subtraction", f"What is {a} - {b}?", str(a - b)
    for i, (a, b, c) in enumerate(
        [
            ("Nori", "Kavi", "Tess"),
            ("Imani", "Finn", "Dax"),
            ("Bao", "Zuri", "Neve"),
            ("Joss", "Asha", "Vik"),
            ("Cy", "Uma", "Zane"),
            ("Bela", "Roy", "Hugo"),
            ("Esther", "Ari", "Diego"),
            ("Eli", "Nova", "Beau"),
        ]
    ):
        x, y = [("navy", "peach"), ("lime", "lilac"), ("tan", "aqua"), ("gray", "teal")][i % 4]
        u, v = [("ticket", "vase"), ("brush", "flag"), ("purse", "drum"), ("cape", "stool")][i // 2]
        yield "copy", f"Repeat exactly: {c} {x} {v}", f"{c} {x} {v}"
        passage = f"{a} has a {x} {u}. {b} has a {y} {v}."
        who, color, obj = (a, x, u) if i % 2 else (b, y, v)
        yield "binding", f"{passage} What does {who} have?", [
            f"{who} has a {color} {obj}",
            f"a {color} {obj}",
            f"{color} {obj}",
        ]
        yield "missing", f"{passage} What does {c} have?", [
            "The text does not say",
            "The passage does not say",
            "It does not say",
            "Unknown",
        ]
        edges = [f"{a} is taller than {b}.", f"{b} is taller than {c}."]
        if i % 2:
            edges[0] = f"{b} is shorter than {a}."
        if i % 4 < 2:
            edges.reverse()
        yield "order", " ".join(edges) + " Who is tallest?", [a, f"{a} is the tallest"]
        yield "followup", [f"My name is {a}.", "What is my name?"], [a, f"Your name is {a}"]
    for prompt, key in [
        ("What is the capital of Italy? Answer in one word.", "Rome"),
        ("How many seconds are in one minute? Give just the number.", ["60", "sixty"]),
        ("What planet do humans live on? Answer with one word.", "Earth"),
        ("How many sides does a triangle have? Give just the number.", ["3", "three"]),
        ("What is the capital of Egypt? One word.", "Cairo"),
        ("How many legs does a spider have? Give just the number.", ["8", "eight"]),
        ("What is the largest ocean on Earth?", ["Pacific", "Pacific Ocean", "The Pacific Ocean"]),
        ("What is the chemical symbol for gold? Give only the symbol.", "Au"),
    ]:
        yield "facts", prompt, key


def stress():
    # Post-training diagnostics. Longer inputs, domain shifts and paraphrases.
    for x, y in [(125, 87), (342, 215), (485, 137), (987, 689)]:
        yield "three_digit", f"What is {x} + {y}?", str(x + y)
        yield "three_digit", f"Calculate {x} - {y}?", str(x - y)
    for i, (a, b, c, d) in enumerate(
        [
            ("Eden", "Io", "Luz", "Tao"),
            ("Fern", "Remy", "Leila", "Vera"),
            ("Blake", "Tia", "Guy", "Anya"),
            ("Ivo", "Ash", "Lei", "Fran"),
            ("Li", "Kit", "Jack", "Eve"),
            ("Ivy", "Kurt", "Joe", "Ken"),
            ("Sal", "Gil", "Pat", "Ali"),
            ("May", "Becky", "Ian", "Rae"),
        ]
    ):
        yield "longer_chain", f"{c} is taller than {d}. {c} is shorter than {b}. {a} is taller than {b}. Who is tallest?", [
            a,
            f"{a} is the tallest",
        ]
        fruit, other = [
            ("plum", "pear"),
            ("melon", "banana"),
            ("cherry", "fig"),
            ("mango", "lime"),
        ][i % 4]
        person, item = (a, fruit) if i % 2 else (b, other)
        yield "paraphrase", f"{a} bought a {fruit}. {b} bought a {other}. Which fruit did {person} buy?", [
            item,
            f"a {item}",
            f"{person} bought a {item}",
        ]


def evaluate(binary, suite=cases):
    counts = Counter()
    hits = Counter()
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        for kind, prompt, allowed in suite():
            turns = prompt if isinstance(prompt, list) else [prompt]
            raw = subprocess.run(
                [binary, "--temporary"],
                input="".join("/generate " + x + "\n" for x in turns),
                text=True,
                capture_output=True,
                timeout=120,
                env=dict(os.environ, HOME=tmp, PULSE_HOME=tmp + "/profile"),
                check=True,
            )
            lines = raw.stdout.strip().splitlines()
            prefix = "Pulse 4 · unverified · "
            if (
                raw.stderr
                or len(lines) != len(turns)
                or any(not l.startswith(prefix) for l in lines)
            ):
                raise RuntimeError(raw.stdout[:160] + raw.stderr[:160])
            replies = [l[len(prefix) :] for l in lines]
            normalize = lambda s: " ".join(s.lower().split()).rstrip(".!?")
            passed = normalize(replies[-1]) in {
                normalize(s) for s in ([allowed] if isinstance(allowed, str) else allowed)
            }
            counts[kind] += 1
            hits[kind] += passed
            rows.append(
                dict(kind=kind, prompt=prompt, accepted=allowed, outputs=replies, passed=passed)
            )
    return dict(
        binary_sha256=hashlib.sha256(binary.read_bytes()).hexdigest(),
        cases_sha256=hashlib.sha256(json.dumps(list(suite())).encode()).hexdigest(),
        exact=sum(hits.values()),
        total=sum(counts.values()),
        per_task=hits,
        checks=rows,
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--stress", action="store_true")
    args = parser.parse_args()
    report = evaluate(args.binary.resolve(), stress if args.stress else cases)
    print(report["exact"], report["total"], report["per_task"], flush=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
