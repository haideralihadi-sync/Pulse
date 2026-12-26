"""Audit the encoded continuation rows locally, independently of text filtering."""

from pathlib import Path
import json
from collections import Counter
import numpy as np
from tokenizers import Tokenizer
from corpus import ASSIST, USER, BOS, END, PAD, V, MASK, digest
from evaluate import CASES, OPEN
from transfer_eval import cases
from curriculum import WIDTHS, BASE, OUTPUT


def audit():
    questions = OPEN + [q for _, q, _ in CASES]
    questions.extend(q[0] if isinstance(q, list) else q for _, q, _ in cases())
    tok = Tokenizer.from_file(str(BASE / "tokenizer.json"))
    excluded = {tuple(tok.encode(q, add_special_tokens=False).ids) for q in questions}
    data = OUTPUT / "curriculum.npz"
    overlap = Counter()
    counts = Counter()
    with np.load(data, allow_pickle=False) as pools:
        for group, width in WIDTHS.items():
            train = pools[group]
            if train.shape[1] != width + 1:
                raise ValueError("Wrong sequence length")
            # A turn starts as a masked user prefix and ends with a supervised END.
            for chunk in np.array_split(train, max(1, len(train) // 2048)):
                ids = chunk & (MASK - 1)
                if np.max(ids) >= V or not np.all(chunk[:, 0] == BOS | MASK):
                    raise ValueError("Bad sequence")
                flag = chunk >= MASK
                is_user = ids == USER
                is_end = ids == END
                is_start = ids == ASSIST
                role = np.cumsum(is_start, axis=1) - np.cumsum(is_end, axis=1)
                target = (role == 1) & ~is_start | is_end
                if (
                    np.any(target == flag)
                    or not np.all(is_user.sum(1) == is_end.sum(1))
                    or np.any(role[:, -1])
                ):
                    raise ValueError("Broken mask")
                if np.any(np.maximum.accumulate(ids == PAD, axis=1) != (ids == PAD)):
                    raise ValueError("Nonterminal padding")
                for r, c in zip(*np.nonzero(is_user)):
                    end = np.argmax(is_start[r, c:]) + c
                    if end <= c + 1:
                        raise ValueError("Empty user input")
                    if tuple(ids[r, c + 1 : end]) in excluded:
                        overlap[group] += 1
                counts["targets"] += int(target.sum())
                counts["users"] += int(is_user.sum())
                counts["examples"] += len(chunk)
    result = dict(
        sha256=digest(data.read_bytes()),
        unique_first_prompts=len(excluded),
        matches=sum(overlap.values()),
        counts=counts,
    )
    print(result)
    (OUTPUT / "audit-inputs.json").write_text(json.dumps(result, indent=2) + "\n")
    if overlap:
        raise ValueError("Found overlap " + str(overlap))


if __name__ == "__main__":
    audit()
