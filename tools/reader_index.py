"""Create a separate optional offline passage index. Never imports questions or labels."""
import os
from pathlib import Path
import sqlite3
import tempfile
from train_reader import dataset


def index(folder, articles):
    folder.mkdir(mode=0o700, parents=True, exist_ok=True)
    st = folder.lstat()
    if folder.is_symlink() or st.st_uid != os.getuid() or st.st_mode & 0o077:
        raise SystemExit('Use an owner-only data directory.')
    with tempfile.TemporaryDirectory(dir=folder) as scratch:
        target = Path(scratch) / 'reader.db'
        db = sqlite3.connect(target)
        try:
            with db:
                db.execute('CREATE VIRTUAL TABLE passages USING fts5(title,body,paragraph UNINDEXED)')
                db.executemany('INSERT INTO passages VALUES(?,?,?)',
                    ((a['title'], b['context'], i) for a in articles
                     for i,b in enumerate(a['paragraphs'],1)))
                db.execute("INSERT INTO passages(passages) VALUES('optimize')")
            n = db.execute('SELECT count(*) FROM passages').fetchone()[0]
            if n != sum(len(a['paragraphs']) for a in articles) or db.execute('PRAGMA integrity_check').fetchone()[0] != 'ok':
                raise ValueError('Passage index verification failed')
        finally:
            db.close()
        target.chmod(0o600)
        target.replace(folder/'reader.db')
        print(n, 'paragraphs indexed in', (folder/'reader.db').stat().st_size, 'bytes.')


if __name__ == '__main__':
    os.umask(0o077)
    index(Path(os.environ.get('PULSE_HOME') or Path.home()/'.pulse-v2'), dataset('train')+dataset('dev'))
