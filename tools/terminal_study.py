"""Build the optional local-only verse database from verified source files."""
from pathlib import Path
import sqlite3
import tempfile
import os
from quran_data import load

os.umask(0o077)
root = Path(os.environ.get('PULSE_HOME') or Path.home()/'.pulse-v2')
root.mkdir(mode=0o700, parents=True, exist_ok=True)
_, rows = load()
with tempfile.TemporaryDirectory(dir=root) as folder:
    file = Path(folder)/'study.db'
    db = sqlite3.connect(file)
    with db:
        db.execute('CREATE TABLE verse(ref TEXT PRIMARY KEY, ar TEXT, en TEXT)')
        db.executemany('INSERT INTO verse VALUES(?,?,?)',
                       ((f'{c}:{v}', ar, en) for c, v, ar, en, _ in rows))
    assert db.execute('SELECT count(*) FROM verse').fetchone()[0] == 6236
    assert db.execute('PRAGMA integrity_check').fetchone()[0] == 'ok'
    db.close()
    file.replace(root/'study.db')
print('Verified 6,236 bilingual verses for local terminal lookup.')
