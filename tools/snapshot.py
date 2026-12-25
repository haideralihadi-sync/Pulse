"""Create a local, single-file chat with a copy of the public lessons. No secrets."""
import argparse
import hashlib
import json
from pathlib import Path
import sqlite3

root=Path(__file__).resolve().parents[1]
cli=argparse.ArgumentParser()
cli.add_argument('database',type=Path)
cli.add_argument('--app',choices=('Pulse-Chat','Pulse-Pocket','Pulse'),default='Pulse-Pocket')
opt=cli.parse_args()
db=sqlite3.connect(opt.database.resolve().as_uri()+'?mode=ro',uri=True)
rows=[]
for (raw,) in db.execute('SELECT item FROM history ORDER BY id'):
    item=json.loads(raw)
    rows.append({k:item[k] for k in ('term','parent','at','sources','next')})
payload=json.dumps(rows,ensure_ascii=True,separators=(',',':')).replace('<',r'\u003c')
version=hashlib.sha256(payload.encode()).hexdigest()[:16]
node=f'<script id="pulse-lessons" type="application/json" data-version="{version}">{payload}</script>'
app=(root/'dist'/(opt.app+'.html')).read_text().replace('<body>','<body>'+node,1)
target=root/'dist/private/Pulse-Offline.html'
target.parent.mkdir(exist_ok=True,mode=0o700)
target.write_text(app)
target.chmod(0o600)
print(len(rows),'lesson records exported to',target)
