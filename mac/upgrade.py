"""Move from the legacy Mote installation. Keep an untouched, stopped copy for recovery."""
from pathlib import Path
import os
import plistlib
import sqlite3
import subprocess
import sys

sys.path.insert(0,str(Path(__file__).resolve().parent))
import setup

def main():
    os.umask(0o077)
    old=setup.HOME.with_name('Mote')
    if setup.HOME.exists() or not (old/'library.sqlite3').is_file():
        raise SystemExit('Upgrade requires an existing Mote library and no previous Pulse installation.')
    agents=[]
    for name,script in [('local.mote.learner','mote.py'),('local.mote.reader','reader.py')]:
        path=setup.path(name)
        config=plistlib.loads(path.read_bytes())
        if config['Label']!=name or str(old/script) not in config['ProgramArguments']:
            raise SystemExit('Unexpected legacy agent. Leaving installation unchanged.')
        agents.append((path,name))
    backup=old/'retired-agents'
    backup.mkdir(mode=0o700)
    try:
        for path,name in agents:
            subprocess.run([setup.CTL,'bootout',setup.DOMAIN+'/'+name],check=True)
            path.rename(backup/path.name)
        setup.HOME.mkdir(mode=0o700)
        source=sqlite3.connect((old/'library.sqlite3').as_uri()+'?mode=ro',uri=True)
        dest=sqlite3.connect(setup.HOME/'library.sqlite3')
        source.backup(dest)
        assert dest.execute('PRAGMA integrity_check').fetchone()[0]=='ok'
        print('Migrated',dest.execute('SELECT count(*) FROM history').fetchone()[0],'lessons')
        dest.close()
        source.close()
        setup.write(setup.HOME/'port',(old/'port').read_bytes())
        setup.install()
    except Exception:
        for label in (setup.READ,setup.WORK):
            if setup.path(label).exists():
                setup.stop(label)
                setup.path(label).rename(setup.HOME/(label+'.disabled'))
        for path,name in agents:
            if (backup/path.name).exists():
                (backup/path.name).rename(path)
                subprocess.run([setup.CTL,'bootstrap',setup.DOMAIN,str(path)],check=True)
        raise

if __name__=='__main__':
    main()
