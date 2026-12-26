"""Locate the original V4.0.0 export without silently chaining continuation runs."""

from pathlib import Path
import hashlib

ROOT = Path(__file__).resolve().parents[2]
BASE = "841d42197210c21c7a3f0cb7bdff7a4ce87fff9c9e0824af3651046fd369920a"


def release():
    for folder in [ROOT / "build/reason/release", ROOT / "models"]:
        weights = folder / "Pulse4.bin"
        if (
            weights.is_file()
            and not weights.is_symlink()
            and hashlib.sha256(weights.read_bytes()).hexdigest() == BASE
        ):
            return folder
    raise ValueError("Place the original tagged Pulse 4.0.0 model files under build/reason/release")
