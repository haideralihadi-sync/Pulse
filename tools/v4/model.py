"""Pulse 4 autoregressive decoder. No pretrained weights or external tokenizer."""

import math
import struct
import torch
from torch import nn
import torch.nn.functional as F
from corpus import V

D, L, H, M, T = 512, 12, 8, 1344, 512
K = D // H


class Norm(nn.Module):
    def __init__(self):
        super().__init__()
        self.scale = nn.Parameter(torch.ones(D))

    def forward(self, x):
        if not hasattr(F, "rms_norm"):
            return self.scale * x * torch.rsqrt(x.square().mean(-1, keepdim=True) + 1e-5)
        return F.rms_norm(x, (D,), self.scale, 1.0e-5)


def rotate(x, c, s):
    a, b = x.view(*x.shape[:-1], K // 2, 2).unbind(-1)
    return torch.stack((a * c - b * s, b * c + a * s), -1).flatten(-2)


class Block(nn.Module):
    def __init__(self):
        super().__init__()
        self.a = Norm()
        self.qkv = nn.Linear(D, 3 * D, bias=False)
        self.out = nn.Linear(D, D, bias=False)
        self.b = Norm()
        self.gate = nn.Linear(D, 2 * M, bias=False)
        self.down = nn.Linear(M, D, bias=False)

    def forward(self, x, c, s, first=None, bridge=None, capture=False):
        B, t, _ = x.size()
        q, k, v = self.qkv(self.a(x)).view(B, t, 3, H, K).transpose(1, 3).unbind(2)
        if bridge is not None:
            v = v + first * bridge.view(1, H, 1, K).to(v.dtype)
        z = F.scaled_dot_product_attention(rotate(q, c, s), rotate(k, c, s), v, is_causal=True)
        x = x + self.out(z.transpose(1, 2).reshape(B, t, D))
        g, u = self.gate(self.b(x)).chunk(2, -1)
        x = x + self.down(F.silu(g) * u)
        return (x, v) if capture else x


class Pulse(nn.Module):
    def __init__(self):
        super().__init__()
        self.table = nn.Embedding(V, D)
        self.blocks = nn.ModuleList(Block() for _ in range(L))
        self.final = Norm()
        angles = torch.outer(torch.arange(T), 10000.0 ** (-torch.arange(0, K, 2) / K))
        self.register_buffer("c", angles.cos(), persistent=False)
        self.register_buffer("s", angles.sin(), persistent=False)
        for name, w in self.named_parameters():
            if w.ndim > 1:
                nn.init.normal_(
                    w,
                    std=0.02
                    / (math.sqrt(2 * L) if name.endswith(("out.weight", "down.weight")) else 1),
                )

    def enable_residuals(self):
        # Zero initialization preserves the original model at the start of tuning.
        if not hasattr(self, "bridges"):
            self.bridges = nn.ParameterList(
                nn.Parameter(self.table.weight.new_zeros(D)) for _ in range(L - 1)
            )

    def features(self, ids):
        x = self.table(ids)
        t = ids.shape[1]
        dtype = torch.get_autocast_dtype("cuda") if torch.is_autocast_enabled() else x.dtype
        c, s = self.c[:t].to(dtype), self.s[:t].to(dtype)
        if hasattr(self, "bridges"):
            x, first = self.blocks[0](x, c, s, capture=True)
            for i in range(1, L):
                x = self.blocks[i](x, c, s, first, self.bridges[i - 1])
        else:
            for layer in self.blocks:
                x = layer(x, c, s)
        return x

    def forward(self, ids, last=False):
        x = self.features(ids)
        return F.linear(self.final(x[:, -1] if last else x), self.table.weight)

    def ordered(self):
        yield self.table.weight
        for layer in self.blocks:
            yield from (
                layer.a.scale,
                layer.qkv.weight,
                layer.out.weight,
                layer.b.scale,
                layer.gate.weight,
                layer.down.weight,
            )
        yield self.final.scale
        yield from getattr(self, "bridges", ())

    @torch.no_grad()
    def export(self, file, quantize):
        # Export the full model first. The int8 pass updates weights for parity tests.
        with open(file, "wb") as f:
            magic = b"PVT4" if quantize else b"PVH4"
            if hasattr(self, "bridges"):
                magic = b"PVR4" if quantize else b"PVS4"
            f.write(struct.pack("<4s6I", magic, V, D, L, H, M, T))
            for w in self.ordered():
                if not w.isfinite().all():
                    raise ValueError("Nonfinite weights")
                if not quantize:
                    f.write(w.half().cpu().numpy().tobytes())
                elif w.ndim == 1:
                    f.write(w.float().cpu().numpy().tobytes())
                else:
                    scale = w.abs().amax(1).clamp_min(1e-9) / 127.0
                    q = (w / scale[:, None]).round().clamp_(-127, 127).to(torch.int8)
                    f.write(scale.float().cpu().numpy().tobytes())
                    f.write(q.cpu().numpy().tobytes())
                    w.copy_(q * scale[:, None])
