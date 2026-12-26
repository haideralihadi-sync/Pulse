"""Native routing, storage isolation, and deterministic guard boundary checks."""

from pathlib import Path
import os
import subprocess
import tempfile
import sys
import sqlite3
import struct

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/v4"))
from verify import validate_weights, D, L

target = Path(sys.argv[1]).resolve()

with tempfile.TemporaryDirectory() as tmp:
    state = Path(tmp).resolve() / "state"
    env = dict(os.environ, HOME=tmp, PULSE_HOME=str(state))

    def chat(*turns, temporary=True):
        cmd = [target] + (["--temporary"] if temporary else [])
        res = subprocess.run(
            cmd,
            env=env,
            input="\n".join(turns) + "\n",
            check=False,
            text=True,
            capture_output=True,
            timeout=120,
        )
        assert not res.returncode and not res.stderr, res.stderr
        return res.stdout.strip()

    assert chat("Add 375 and 168.", "double it").splitlines() == ["543", "1086"]
    assert chat("Subtract 92 from 187.") == "95"
    assert chat("/solve Multiply 7.5 by 4?") == "30"
    assert chat("Divide 12 by 0").startswith("I couldn't calculate")
    assert chat("Add 3 and 7 or 8") != "10"
    assert "unverified" in chat("/generate Add 7 and 5.")
    prompt = "Uma is faster than Ana. Luca is slower than Ana. Who is the fastest?"
    response = chat(prompt, "/why")
    assert "Uma is the fastest" in response and "#2  Ana is faster than Luca." in response, response
    assert "unverified" in chat("/generate " + prompt)
    assert "Conflicting comparisons" in chat(
        "A is older than B. A is younger than B. Who is oldest?"
    )
    assert "Unknown" in chat("M is older than N. F is older than G. Is M older than F?")
    assert "Unknown" in chat("Jay is taller than Sam. Kim is taller than Sam. Who is tallest?")
    assert "No." in chat("/solve Jim is heavier than Mia. Is Jim lighter than Mia?")
    response = chat("Ty owns a pen. Roy owns a car. Ty owns a cap. What does Ty own?")
    assert (
        "#1  Ty owns a pen." in response
        and "#3  Ty owns a cap." in response
        and "Roy" not in response
    )
    assert "does not say" in chat("Alina reads a book. What does Ali read?")
    assert "From your passage" not in chat("Nia needs a hat. Alf owns a box. What does Nia need?")
    assert "Skipped sensitive" in chat("Don't remember that. What does Mae need?")
    assert not state.exists()

    # Force only the accumulated score, then process a real turn across each threshold.
    # A paused head stays in the database. Its influence on /score must be zero.
    phrase = "A robin is a bird."
    cmd = "/score " + phrase
    baseline = chat(cmd)
    chat(*([phrase] * 5), temporary=False)
    path = state / "memory.db"
    assert chat(cmd, temporary=False) != baseline

    def prime(gain):
        with sqlite3.connect(path) as db:
            db.execute("UPDATE guard_v4 SET turns=3,tokens=63,gain=?", (gain,))
        return chat(phrase, "/lm", temporary=False)

    assert "paused · 1 pauses" in prime(-100)
    assert chat(cmd, temporary=False) == baseline
    assert "active · 1 pauses · 1 resumes" in prime(100)
    assert chat(cmd, temporary=False) != baseline
    chat("/forget-patterns", temporary=False)
    assert chat(cmd, temporary=False) == baseline
    with sqlite3.connect(path) as db:
        assert db.execute("SELECT COUNT(*) FROM guard_v4").fetchone()[0] == 0

raw = bytearray((ROOT / "models/Pulse4.bin").read_bytes())
if raw[:4] == b"PVT4":
    raw[:4] = b"PVR4"
    raw.extend(bytes((L - 1) * D * 4))
validate_weights(raw)
struct.pack_into("<f", raw, len(raw) - 4, float("nan"))
try:
    validate_weights(raw)
except ValueError:
    pass
else:
    raise AssertionError("Nonfinite value skip accepted")
print("Native evidence, raw generation isolation, pause, resume, reset and input checks passed.")
