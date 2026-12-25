"""Embed the offline app and service worker into a single deployable module."""
import hashlib
import json
from pathlib import Path
root=Path(__file__).resolve().parents[1]
app=(root/'dist/Pulse-Chat.html').read_text()
app=app.replace('<head>','<head><meta name="pulse-cloud" content="1"><link rel="manifest" href="/manifest.webmanifest"><link rel="icon" href="/icon.svg">',1)
app=app.replace("img-src data:; connect-src", "worker-src 'self'; manifest-src 'self'; img-src data: 'self'; connect-src 'self'",1)
sw=(root/'cloud/sw.js').read_text()
sw=sw.replace('__BUILD__',hashlib.sha256((app+sw).encode()).hexdigest()[:16])
source=(root/'cloud/worker.mjs').read_text()
source=source.replace("'__PULSE_SHELL__'",json.dumps(app)).replace("'__PULSE_SW__'",json.dumps(sw))
(root/'dist/worker.mjs').write_text(source)
