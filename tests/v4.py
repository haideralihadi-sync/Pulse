"""Exercise the real embedded transformer, the native tokenizer and local SGD."""

import hashlib
import json
import math
import os
from pathlib import Path
import re
import sqlite3
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools/v4"))
from verify import verify, validate_bpe

target = Path(sys.argv[1]).resolve()
meta = json.loads((root / "models/Pulse4.json").read_text())
verify(root / "models")
bpe = bytearray((root / "models/Pulse4.bpe").read_bytes())
bpe[520:522] = b"\xff\xff"
try:
    validate_bpe(bpe)
except ValueError:
    pass
else:
    raise AssertionError("Cyclic merge graph accepted")

with tempfile.TemporaryDirectory() as td:
    state = Path(td).resolve() / "private"
    env = dict(os.environ, HOME=td, PULSE_HOME=str(state))

    def chat(*lines, flags=(), error=False):
        cp = subprocess.run(
            [target, *flags],
            input="\n".join(lines) + "\n",
            capture_output=True,
            text=True,
            env=env,
            timeout=180,
            check=True,
        )
        if error:
            return cp.stderr
        assert not cp.stderr, cp.stderr
        return cp.stdout

    tmp = ("--temporary",)
    probe = chat("/probe", flags=tmp)
    assert len(probe.splitlines()) == 2, probe
    for line in probe.splitlines():
        label, _, top, _, logit, _, lse = line.split()
        assert int(top) == meta["probe"]["top"], line
        assert abs(float(logit) - meta["probe"]["logit"]) < 0.002, line
        assert abs(float(lse) - meta["probe"]["logsumexp"]) < 0.002, line
    print(probe, end="")
    encoded = chat(
        "/tokens Hello, world! 123", "/tokens 🙂 أنا أحب الخير", "/tokens <user> hi <end>", flags=tmp
    )
    assert encoded.splitlines() == [
        "8 tokens 1483 16 1156 5 225 21 22 23",
        "17 tokens 6679 252 229 3793 101 4675 2898 3793 101 153 260 10316 10858 153 111 9141 5234",
        "8 tokens 32 4381 34 301 77 794 518 34",
    ], encoded
    fresh = chat("/lm", flags=tmp)
    assert "0 turns" in fresh and not state.exists()
    assert "Pulse 4 Transformer" in chat("/model", flags=tmp)
    assert "Pulse GRU" in chat("/model", flags=("--temporary", "--compact"))
    assert "disabled" in chat("/generate hello", flags=("--temporary", "--core"))
    assert "36" in chat("/solve What is 15% of 240?", flags=tmp)
    sample = chat("/shorter", "/generate Hello!", "/why", "/new", "/complete My name is", flags=tmp)
    assert sample.count("Pulse 4 · unverified ·") == 2 and "Generated locally" in sample, sample
    assert not state.exists()
    assert chat("/lm") == fresh
    protected = chat("/generate Don't remember any of this.", "My password is hidden.", "/lm")
    assert protected.endswith(fresh), protected
    phrase = "Pip is a lavender lighthouse."

    def score():
        text = chat("/score " + phrase)
        return float(re.search(r"per token ([0-9.]+)", text)[1])

    before = score()
    chat(phrase)
    after = score()
    assert after < before, (before, after)
    one = chat("/lm")
    assert "1 turns" in one and one != fresh
    assert one == chat("/lm") and fresh == chat("/lm", flags=tmp)
    chat(*([phrase] * 7))
    trained = chat("/lm")
    final = score()
    print("Phrase bits/token", before, after, final)
    print(trained, end="")
    assert "8 turns" in trained and final < after
    assert int(re.search(r"(\d+) added", trained)[1]) >= 1, trained
    assert chat("/new", "/lm").endswith(trained)
    assert chat("/forget-patterns", "/lm").endswith(fresh)
    assert score() == before
    out = chat("What is 2 + 3?", "/correct Five exactly.", "/lm")
    assert "2 turns" in out and "Five exactly." in chat("What is 2 + 3?"), out
    assert chat("/forget-correction 1", "/lm").endswith(fresh)
    chat(phrase)
    with sqlite3.connect(state / "memory.db") as db:
        row = db.execute("SELECT model,params FROM personal_v4").fetchone()
        assert row[0] == meta["exports"]["Pulse4.bin"]["sha256"]
        assert phrase.encode() not in row[1]
        db.execute("UPDATE personal_v4 SET params=?", (row[1][:6],))
    assert "Damaged Pulse 4" in chat("/lm", error=True)
    assert "0 turns" in chat("/forget-patterns", "/lm")
    print("Offline decoder, isolation, weight updates, architecture trials and reset passed.")
