"""Build the continuation curriculum locally. No profiles, generated predictions or test labels."""

from collections import Counter
import json
import re
import random
from pathlib import Path
import numpy as np
from tokenizers import Tokenizer
from corpus import digest, pack, split_id, parquet, MASK, PAD
from identity import LESSONS
from release_base import release
from shards import PLAN

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / "build/v4"
OUTPUT = ROOT / "build/reason"
NAMES = """Alex Amira Anita Amy Arjun Arthur Bella Bruno Caleb Chloe Clara David Devon Diego Dina
Evan Farah Fatima Felix Gabriel Gina Hana Henry Ian Ibrahim Isabel Kai Karla Ken Kim Lena Lily
Lucas Luis Luna Maia Malik Marco Mari Mateo Nina Noor Omar Oscar Pat Paul Rina Rosa Ruby Ruth Saira
Sasha Simon Sofia Talia Theo Tim Tony Will Xena Yara Yusuf Zoe Zara Ada Ben Lila Maya Sam Rei Tom
Elena Hassan Sara Max Jules Emma Leo Ryan Jia Eric Pia Val Gus Quinn Amara Mia Iris Ravi Mina""".split()
COLORS = "red pink blue brown green black white purple silver yellow copper gold turquoise violet orange crimson scarlet coral".split()
ITEMS = "bag box cup key card rock watch toy ball rug jar ring glass scarf book bike mug hat shoe pen pencil coin coat map bike plate lamp ribbon bottle camera notebook flower basket chair".split()
WIDTHS = dict(
    math=64, order=64, binding=64, copy=64, dialogue=64, reasoning=96, writing=128, public=256
)


def synthetic(rng, n, reserved):
    def people():
        if rng.random() < 0.45:
            return rng.sample(NAMES, 3)
        return [
            "".join(
                rng.choice("bcdfghjklmnprstvz") + rng.choice("aeiou")
                for _ in range(rng.randint(1, 3))
            ).title()
            + rng.choice(["", "n", "s", "m"])
            for _ in range(3)
        ]

    for _ in range(n):
        x, y = rng.randrange(100), rng.randrange(100)
        op = rng.choice(["+", "-"])
        if op == "-" and x < y:
            x, y = y, x
        if (min(x, y), max(x, y)) not in reserved:
            answer = str(x + y if op == "+" else x - y)
            q = f"{x} {op} {y}"
            prompts = [
                f"What is {q}?",
                f"Calculate {q}?",
                f"Solve {q}.",
                f"{q} =",
                f"Add {x} and {y}." if op == "+" else f"Subtract {y} from {x}.",
            ]
            yield "math", [rng.choice(prompts), answer]
        a, b, c = people()
        if len({a, b, c}) < 3:
            continue
        u, v = rng.sample(COLORS, 2)
        i, j = rng.sample(ITEMS, 2)
        if rng.random() < 0.3:
            text = f"{a} {u} {i}" if rng.random() < 0.6 else f"{i} {c} {v} {b}"
            yield "copy", [rng.choice(["Repeat exactly: ", "Copy: ", "Repeat: "]) + text, text]
        relations = [
            rng.choice([f"{s} is taller than {t}.", f"{t} is shorter than {s}."])
            for s, t in [(a, b), (b, c)]
        ]
        rng.shuffle(relations)
        target, attr = rng.choice([(a, "tallest"), (c, "shortest")])
        yield "order", [" ".join(relations) + f" Who is {attr}?", f"{target} is the {attr}."]
        verb = rng.choice(["has", "has", "has", "owns", "carries"])
        ask = {"has": "have", "owns": "own", "carries": "carry"}[verb]

        def noun(z, k):
            return ("an " if z[0] in "aeiou" else "a ") + f"{z} {k}"

        facts = {a: f"{a} {verb} {noun(u,i)}.", b: f"{b} {verb} {noun(v,j)}."}
        name = rng.choice([a, a, b, b, c])
        yield "binding", [
            " ".join(facts.values()) + f" What does {name} {ask}?",
            facts.get(name, "The text does not say."),
        ]
        if rng.random() < 0.4:
            yield "dialogue", rng.choice(
                [
                    [
                        f"My name is {a}.",
                        f"Nice to meet you, {a}.",
                        "What is my name?",
                        f"Your name is {a}.",
                    ],
                    [f"I like {u}.", f"You like {u}.", "Which color do I like?", f"You like {u}."],
                    [
                        f"My pet is called {a}.",
                        f"I'll remember the name {a}.",
                        "What is my pet called?",
                        f"Your pet is called {a}.",
                    ],
                    [f"My code is {u} {i}.", "Got it.", "Repeat my code.", f"{u} {i}"],
                ]
            )
        if rng.random() < 0.5:
            place, other = rng.sample(
                [
                    "shelf",
                    "closet",
                    "drawer",
                    "bag",
                    "desk",
                    "garage",
                    "cabinet",
                    "basket",
                    "pocket",
                    "kitchen",
                    "garden",
                    "hall",
                ],
                2,
            )
            yield "reasoning", rng.choice(
                [
                    [
                        f"The {i} is in the {place}. {a} moved the {i} to the {other}. Where is the {i} now?",
                        f"The {i} is in the {other}.",
                    ],
                    [
                        f"{a} gave a {i} to {b}. {b} gave it to {c}. Who has the {i} now?",
                        f"{c} has the {i}.",
                    ],
                    [
                        f"{a} is older than {b}. {b} is older than {c}. Is {a} older than {c}? Explain.",
                        f"Yes. {a} is older than {b}, who is older than {c}.",
                    ],
                    [
                        f"{a} is older than {b}. {b} is older than {c}. Is {c} older than {a}? Explain.",
                        f"No. {c} is younger than {b}, who is younger than {a}.",
                    ],
                    [f"The {i} is {u}. The {j} is {v}. What color is the {j}?", v],
                    [f"The {i} is {u}. The {j} is {v}. What color is the {i}?", u],
                ]
            )
        if rng.random() < 0.16:
            action = rng.choice(
                [
                    "feeding my cat",
                    "washing the dishes",
                    "helping with my homework",
                    "bringing lunch",
                    "lending me your bike",
                    "checking the report",
                    "watering the plants",
                    "fixing the sink",
                    "watching the dog",
                    "showing me around",
                    "listening to me",
                    "giving me a ride",
                    "organizing the party",
                    "sending the notes",
                    "covering my shift",
                ]
            )
            yield "writing", [
                rng.choice(
                    [
                        f"Write a thank-you note to {a} for {action}.",
                        f"Help me thank {a} for {action}.",
                        f"Draft a message thanking {a} for {action}.",
                    ]
                ),
                rng.choice(
                    [
                        f"Hi {a}, thank you for {action}. I really appreciate your help!",
                        f"Thanks for {action}, {a}. It made my day easier.",
                    ]
                ),
            ]
    for questions, answers in LESSONS:
        for q in questions:
            yield "dialogue", [q, rng.choice(answers)]
    for topic in [
        "history",
        "biology",
        "chemistry",
        "science",
        "geography",
        "English",
        "math",
        "algebra",
        "physics",
        "French",
        "art",
        "astronomy",
        "economics",
        "music theory",
        "geometry",
        "programming",
    ]:
        for m in range(20, 125, 5):
            for q in [
                f"Make a {m} minute study plan for {topic}.",
                f"I have {m} minutes to study {topic}. How should I use them?",
            ]:
                yield "writing", [
                    q,
                    f"Spend 5 minutes reviewing your {topic} notes, {m-10} minutes on practice questions and 5 minutes checking your mistakes.",
                ]


def build():
    from evaluate import CASES, OPEN
    from transfer_eval import cases

    normalize = lambda s: " ".join(re.findall(r"[a-z0-9]+", s.lower()))
    excluded = {normalize(q) for _, q, _ in CASES}
    excluded.update(map(normalize, OPEN))
    excluded.update(normalize(q[0] if isinstance(q, list) else q) for _, q, _ in cases())
    reserved = set()
    for prompt in excluded:
        nums = list(map(int, re.findall(r"\d+", prompt)))
        if len(nums) == 2:
            reserved.add(tuple(sorted(nums)))
    OUTPUT.mkdir(exist_ok=True)
    report = json.loads((release() / "Pulse4.json").read_text())
    for name in ["tokenizer.json", "seed.npz"]:
        if digest((BASE / name).read_bytes()) != report["inputs"]["hashes"][name]:
            raise ValueError(name)
    tok = Tokenizer.from_file(str(BASE / "tokenizer.json"))
    streams = {}
    seen = set()
    counts = Counter()
    rng = random.Random(749)

    def process(stream):
        for kind, doc in stream:
            first = normalize(doc[0])
            key = split_id(doc)
            if first in excluded or key % 101 == 0 or key in seen:
                continue
            if kind == "public" and (len(doc[0]) > 900 or len(doc[1]) > 900):
                continue
            seen.add(key)
            yield kind, doc, key % 37 == 0

    def public():
        for name, cap in [
            ("daily", 3000),
            ("hermes", 80000),
            ("constraints", 14000),
            ("mathqa", 11000),
        ]:
            path = BASE / "cache" / (name + ".parquet")
            if digest(path.read_bytes()) != next(x["digest"] for x in PLAN if x["name"] == name):
                raise ValueError(name)
            for doc in parquet(path, cap):
                yield "public", doc[:4] if name == "daily" else doc[:2]

    import itertools

    stream = process(itertools.chain(synthetic(rng, 35000, reserved), public()))
    while batch := list(itertools.islice(stream, 512)):
        for (kind, doc, dev), ids in zip(batch, pack(tok, [d for _, d, _ in batch])):
            n = WIDTHS[kind] + 1
            if len(ids) > n:
                continue
            row = np.full(n, PAD | MASK, dtype=np.uint16)
            row[: len(ids)] = ids
            key = ("dev_" if dev else "") + kind
            streams.setdefault(key, []).append(row)
            counts[key] += 1
    arrays = {k: np.stack(v) for k, v in streams.items()}
    with np.load(BASE / "seed.npz", allow_pickle=False) as seed:
        for k in ["answer_valid", "valid"]:
            arrays[k] = np.lib.stride_tricks.sliding_window_view(seed[k], 513)[::512][:96].copy()
    file = OUTPUT / "curriculum.npz"
    np.savez_compressed(file, **arrays)
    print(counts, file.stat().st_size, digest(file.read_bytes()))


if __name__ == "__main__":
    build()
