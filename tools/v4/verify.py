"""Validate the two native resources before assembling them into the executable."""

import hashlib
import json
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
V, D, L, H, M, T = 12288, 512, 12, 8, 1344, 512


def require(ok, why):
    if not ok:
        raise ValueError(why)


def validate_bpe(buf):
    require(
        len(buf) == 520 + 4 * (V - 261) and buf[:8] == struct.pack("<4sI", b"PBT4", V),
        "Invalid BPE layout",
    )
    require(set(struct.unpack_from("<256H", buf, 8)) == set(range(5, 261)), "Invalid alphabet")
    widths = [1] * 261
    seen = set()
    for a, b in struct.iter_unpack("<HH", buf[520:]):
        require(
            min(a, b) >= 5 and max(a, b) < len(widths) and (a, b) not in seen,
            "Invalid BPE dependency",
        )
        widths.append(widths[a] + widths[b])
        require(widths[-1] <= 40, "Overlong merge")
        seen.add((a, b))


def validate_weights(buf):
    require(
        sys.byteorder == "little" and struct.calcsize("f") == 4,
        "Requires a little-endian float32 host",
    )
    require(
        buf[:4] in (b"PVT4", b"PVR4") and buf[4:28] == struct.pack("<6I", V, D, L, H, M, T),
        "Invalid transformer dimensions",
    )
    offset = 28

    def block(rows, cols=0):
        nonlocal offset
        vec = struct.unpack_from("<%df" % rows, buf, offset)
        require(
            all(math.isfinite(v) and abs(v) < 100 and (not cols or v > 0) for v in vec),
            "Invalid scale",
        )
        offset += rows * (4 + cols)

    block(V, D)
    for _ in range(L):
        block(D)
        block(3 * D, D)
        block(D, D)
        block(D)
        block(2 * M, D)
        block(D, M)
    block(D)
    if buf[:4] == b"PVR4":
        block((L - 1) * D)
    require(offset == len(buf), "Unexpected checkpoint length")


def verify(path):
    report = json.loads((path / "Pulse4.json").read_text())
    bpe = (path / "Pulse4.bpe").read_bytes()
    weights = (path / "Pulse4.bin").read_bytes()
    sha = hashlib.sha256(weights).hexdigest()
    require(sha == report["exports"]["Pulse4.bin"]["sha256"], "Pulse 4 weights failed checksum")
    require(
        hashlib.sha256(bpe).hexdigest() == report["inputs"]["hashes"]["merges.bin"],
        "Wrong tokenizer",
    )
    require(
        report["parameters"] == 43659776 + ((L - 1) * D if weights[:4] == b"PVR4" else 0)
        and report["dimensions"] == [V, D, L, H, M, T],
        "Wrong architecture",
    )
    require(
        report["tokens"] == sum(report["sources"].values()) == report["batch"] * T * report["step"],
        "Bad token count",
    )
    require(
        report["deployed"]["answer_loss"] < report["history"][0]["answer_loss"], "Untrained export"
    )
    validate_bpe(bpe)
    validate_weights(weights)
    return sha


if __name__ == "__main__":
    digest = verify(ROOT / "models")
    (ROOT / "build/v4_verified.h").write_text('#define PULSE_V4_KEY "' + digest + '"\n')
    print("Verified Pulse 4", digest)
