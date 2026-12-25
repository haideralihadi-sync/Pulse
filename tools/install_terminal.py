"""Install one native terminal executable in the current user's local bin."""
import os
from pathlib import Path
import hashlib
import shutil
import tempfile

root = Path(__file__).resolve().parents[1]
binary = root/'build/pulse-terminal'
target = Path.home()/'.local/bin/pulse'
receipt = target.with_name('.pulse-receipt')
target.parent.mkdir(parents=True, exist_ok=True)
if target.is_symlink() or receipt.is_symlink():
    raise SystemExit('A symlink occupies the install path. No file was replaced.')
if target.exists():
    if not receipt.is_file() or hashlib.sha256(target.read_bytes()).hexdigest() != receipt.read_text().strip():
        raise SystemExit('A different executable occupies the install path. No file was replaced.')
if receipt.exists() and not target.exists():
    raise SystemExit('Check the existing installation receipt before installing.')
with tempfile.TemporaryDirectory(dir=target.parent) as staging:
    copy = Path(staging)/'pulse'
    shutil.copyfile(binary, copy)
    copy.chmod(0o755)
    digest = Path(staging)/'receipt'
    digest.write_text(hashlib.sha256(copy.read_bytes()).hexdigest()+'\n')
    os.replace(copy, target)
    os.replace(digest, receipt)
print('Installed', target)
