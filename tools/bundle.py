"""Create the release from tracked source and the portable output allowlist."""
from pathlib import Path
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED

root=Path(__file__).resolve().parents[1]
version=(root/'VERSION').read_text().strip()
tracked=subprocess.check_output(['git','ls-files','-z'],cwd=root).decode().strip('\0').split('\0')
if 'Makefile' not in tracked:
    raise SystemExit('Use a checked-out Pulse repository.')
for name in tracked:
    if name.startswith(('build/','dist/','state/','.env')) or name.endswith(('.sqlite3','.log','.key','.mchat','.pem')):
        raise ValueError('Unexpected private or generated file in source index')
output=root/'dist'/('Pulse-'+version+'.zip')
with ZipFile(output,'w',ZIP_DEFLATED,compresslevel=9) as archive:
    for name in sorted(set(tracked+['dist/Pulse-Chat.html','dist/worker.mjs'])):
        if (root/name).is_symlink():
            raise ValueError('Symlinks are excluded')
        archive.write(root/name,'Pulse/'+name)
print(output)
