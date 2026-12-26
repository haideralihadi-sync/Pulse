"""Optional CPU check in a PyTorch training environment. No network or GPU."""

from pathlib import Path
import tempfile, sys, hashlib, json
import torch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/v4"))
from model import Pulse
from restore import restore
from verify import validate_weights
from balance import select
from continue_train import priorities, SKILLS

torch.set_num_threads(4)
torch.manual_seed(413)
model = Pulse()
x = torch.tensor([[0, 2, 111, 302, 3, 1281, 38, 1]])
with torch.no_grad():
    original = model(x)
    model.enable_residuals()
    assert torch.equal(original, model(x))
assert sum(p.numel() for p in model.parameters()) == 43665408
model(x, last=True).square().mean().backward()
for w in model.bridges:
    assert torch.isfinite(w.grad).all() and torch.count_nonzero(w.grad)
with torch.no_grad(), tempfile.TemporaryDirectory() as td:
    for w in model.bridges:
        w.normal_(std=0.12)
    z = model(x)
    assert not torch.equal(original, z)
    # Later tokens cannot affect earlier predictions.
    changed = x.clone()
    changed[:, 5:] = 8
    assert torch.equal(z[:, :5], model(changed)[:, :5])
    path = Path(td) / "Pulse4.bin"
    model.export(path, True)
    validate_weights(path.read_bytes())
    report = Path(td) / "report.json"
    report.write_text(
        json.dumps(
            {"exports": {"Pulse4.bin": {"sha256": hashlib.sha256(path.read_bytes()).hexdigest()}}}
        )
    )
    resumed = restore(path, report)
    assert torch.equal(model(x), resumed(x))
    for a, b in zip(model.bridges, resumed.bridges):
        assert torch.equal(a, b)

easy = {k: 0.01 for k in SKILLS}
hard = {**easy, "order": 2}
assert priorities(hard)[1] > priorities(easy)[1] and min(priorities(easy)) > 0
metrics = [
    {"objective": o, "loss": {"valid": v, "answer_valid": a}}
    for o, v, a in [(5.0, 1.0, 1.0), (4.0, 1.02, 1.01), (1.0, 1.2, 0.9), (0.5, 0.9, 1.2)]
]
assert select(metrics) == metrics[1]
print(
    "Zero path, gradients, causality, export parity, adaptive sampling and retention gates passed."
)
