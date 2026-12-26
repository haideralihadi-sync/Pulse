"""Pulse 4 formats. Read only hash-pinned public data or synthetic local exercises."""

from pathlib import Path
import hashlib
import json
import random
import re
import struct
import numpy as np

BOS, END, USER, ASSIST, PAD = range(5)
V = 12288
MASK = 32768
MIX = "1a3527270ec30fdd70507bd2f4f84d7c33025e2e27c573f6d38b137fc9af6d39"
SQUAD = "68dcfbb971bd3e96d5b46c7177b16c1a4e7d4bdef19fb204502738552dede002"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def split_id(messages):
    # Group by prompt so alternate answers cannot leak across the split.
    prompt = messages[0]
    if len(messages) > 2 and len(prompt) < 30:
        prompt += "\n" + messages[2]
    return int.from_bytes(
        hashlib.blake2b(prompt.lower().strip().encode(), digest_size=8).digest(), "little"
    )


def clean(s):
    if not isinstance(s, str):
        return ""
    return re.sub(r"[\x00-\x08\x0b-\x1f\x7f]", "", s.replace("\r\n", "\n")).strip()


def texts(row):
    if "messages" not in row:
        text = next((clean(row.get(k)) for k in ("text", "content", "code") if row.get(k)), "")
        if len(text) < 70:
            return []
        return [text[:12000]]
    seq = []
    for msg in row.get("messages") or []:
        role = msg.get("role")
        if role == "system":
            continue
        if role != ("assistant" if len(seq) % 2 else "user"):
            break
        s = clean(msg.get("content"))
        if not s or len(s) > 9000:
            break
        seq.append(s)
        if len(seq) >= 10:
            break
    return seq[: 2 * (len(seq) // 2)]


def parquet(path, cap):
    import pyarrow.parquet as pq

    shard = pq.ParquetFile(path)
    cols = [k for k in ("text", "content", "code", "messages") if k in shard.schema_arrow.names]
    if not cols:
        raise ValueError("No supported column")
    for batch in shard.iter_batches(1024, columns=cols, use_threads=False):
        for row in batch.to_pylist():
            doc = texts(row)
            if doc:
                yield doc
            cap -= 1
            if cap <= 0:
                return


def pack(tokenizer, docs):
    # Mark user text as context only for instruction tuning. Pretraining strips the flag.
    encode = getattr(tokenizer, "encode_batch_fast", tokenizer.encode_batch)
    encoded = iter(encode([s for d in docs for s in d], add_special_tokens=False))
    for doc in docs:
        seq = [BOS | MASK]
        if len(doc) == 1:
            seq.extend(next(encoded).ids)
            seq.append(END)
        else:
            for i in range(len(doc)):
                ids = next(encoded).ids
                if i % 2:
                    seq.extend(ids)
                    seq.append(END)
                else:
                    seq.append(USER | MASK)
                    seq.extend(x | MASK for x in ids)
                    seq.append(ASSIST | MASK)
        yield np.asarray(seq, dtype="<u2")


def exercises(count=9000):
    """Small, explicit lessons for grounding, formatting and uncertainty."""
    rng = random.Random(4128)
    colors = "violet blue yellow silver green amber black pink red white orange".split()
    objects = "shelf coat bottle lamp plate pen watch box car stone kite mug bike book".split()
    names = "Ada Ben Lila Maya Sam Rei Tom Elena Hassan Sara Max Jules Emma Leo Ryan Jia Eric Pia Val Gus Quinn Amara Mia Iris Ravi Mina".split()
    for i in range(count):
        a, b, c = rng.sample(names, 3)
        item, other = rng.sample(objects, 2)
        u, v = rng.sample(colors, 2)
        if i % 5 == 0:
            n, m = rng.randrange(15), rng.randrange(12)
            op = rng.choice(["+", "-", "*"])
            value = {"+": n + m, "-": n - m, "*": n * m}[op]
            yield [rng.choice(["What is ", "Calculate ", "Solve "]) + f"{n} {op} {m}?", str(value)]
        elif i % 5 == 1:
            yield [
                f"My name is {a}.",
                f"Nice to meet you, {a}.",
                "What is my name?",
                f"Your name is {a}.",
            ]
        elif i % 5 == 2:
            yield [
                f"{a} is taller than {b}. {b} is taller than {c}. Who is tallest?",
                f"{a} is the tallest.",
            ]
        elif i % 5 == 3:
            yield [f"Repeat exactly: {a} {u} {item}", f"{a} {u} {item}"]
        else:
            who = rng.choice([a, b, c])
            yield [
                f"{a} has a {u} {item}. {b} has a {v} {other}. What does {who} have?",
                (
                    f"{a} has a {u} {item}."
                    if who == a
                    else f"{b} has a {v} {other}." if who == b else "The text does not say."
                ),
            ]


def seed_inputs(root):
    data = (root / "build/language-data/public.json").read_bytes()
    raw = (root / "build/training/train-v2.0.json").read_bytes()
    if digest(data) != MIX or digest(raw) != SQUAD:
        raise ValueError("Public input hash mismatch")
    for source, s in json.loads(data):
        parts = s[6:].split("\nPulse: ", 1) if s.startswith("User: ") else [s]
        yield source, parts
    for art in json.loads(raw)["data"]:
        for passage in art["paragraphs"]:
            body = passage["context"]
            if len(body) > 1100:
                continue
            q = passage["qas"][0]
            text = q["answers"][0]["text"] if q["answers"] else "The passage does not say."
            yield "squad", [
                f"Read the passage and give a short answer.\n{body}\nQuestion: {q['question']}",
                text,
            ]
    for d in exercises():
        yield "exercises", d


def bpe_bytes():
    original = list(range(33, 127)) + list(range(161, 173)) + list(range(174, 256))
    result = {i: chr(i) for i in original}
    for i in range(256):
        if i not in result:
            result[i] = chr(256 + len(result) - len(original))
    return result


def export_merges(tokenizer, path):
    obj = json.loads(tokenizer.to_str())["model"]
    vocab = obj["vocab"]
    table = bpe_bytes()
    assert len(vocab) == V and set(vocab[x] for x in table.values()) == set(range(5, 261))
    buf = bytearray(b"PBT4" + struct.pack("<I", V))
    buf.extend(struct.pack("<256H", *(vocab[table[i]] for i in range(256))))
    for n, pair in enumerate(obj["merges"]):
        a, b = pair if isinstance(pair, list) else pair.split(" ")
        assert vocab[a + b] == 261 + n
        buf.extend(struct.pack("<HH", vocab[a], vocab[b]))
    assert len(buf) == 520 + 4 * (V - 261)
    path.write_bytes(buf)
