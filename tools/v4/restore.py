"""Import a local Pulse export into its original PyTorch architecture."""

from pathlib import Path
import struct
import hashlib
import json


def restore(path, report):
    import torch
    import numpy as np
    from model import Pulse, V, D, L, H, M, T

    path = Path(path)
    data = path.read_bytes()
    meta = json.loads(Path(report).read_text())
    key = "Pulse4.fp16" if data[:4] in (b"PVH4", b"PVS4") else "Pulse4.bin"
    if hashlib.sha256(data).hexdigest() != meta["exports"][key]["sha256"]:
        raise ValueError("Wrong checkpoint or training record")
    if data[:4] not in (b"PVH4", b"PVT4", b"PVR4", b"PVS4") or struct.unpack_from(
        "<6I", data, 4
    ) != (V, D, L, H, M, T):
        raise ValueError("Unsupported format")
    offset = 28

    def read(dtype, count):
        nonlocal offset
        arr = np.frombuffer(data, dtype=dtype, offset=offset, count=count)
        offset += arr.nbytes
        return torch.from_numpy(arr.astype(np.float32, copy=True))

    network = Pulse()
    if data[:4] in (b"PVR4", b"PVS4"):
        network.enable_residuals()
    with torch.no_grad():
        for w in network.ordered():
            if key == "Pulse4.fp16":
                values = read("<f2", w.numel()).view(w.shape)
            elif w.ndim == 1:
                values = read("<f4", w.numel())
            else:
                scale = read("<f4", len(w))
                values = read("i1", w.numel()).view(w.shape) * scale[:, None]
            if not values.isfinite().all():
                raise ValueError("Invalid weights")
            w.copy_(values)
    if len(data) != offset:
        raise ValueError("Trailing bytes in model")
    return network


if __name__ == "__main__":
    import argparse
    import torch

    parser = argparse.ArgumentParser()
    parser.add_argument("weights", type=Path)
    parser.add_argument("report", type=Path)
    args = parser.parse_args()
    model = restore(args.weights, args.report)
    ids = json.loads(args.report.read_text())["probe"]["ids"]
    with torch.no_grad():
        y = model(torch.tensor([ids]), last=True)[0]
        print(
            "parameters",
            sum(p.numel() for p in model.parameters()),
            "top",
            int(y.argmax()),
            "logit",
            float(y.max()),
            "logsumexp",
            float(y.logsumexp(0)),
        )
