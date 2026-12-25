"""Install two per-user launch agents or unregister them while keeping all data."""
import argparse
import json
import os
from pathlib import Path
import plistlib
import secrets
import socket
import subprocess
import sys

ROOT=Path(__file__).resolve().parent.parent
HOME=Path.home()/'Library/Application Support/Pulse'
AGENTS=Path.home()/'Library/LaunchAgents'
DOMAIN='gui/'+str(os.getuid())
WORK='local.pulse.learner'
READ='local.pulse.reader'
CTL='/bin/launchctl'
PYTHON='/usr/bin/python3'


def job(name, port):
    script, args=('pulse.py',['tick']) if name==WORK else ('reader.py',[])
    cfg=dict(Label=name,ProgramArguments=[PYTHON,'-I','-B',str(HOME/script),*args],
             ProcessType='Background' if name==WORK else 'Interactive',
             StandardErrorPath=str(HOME/(name+'.log')),Umask=0o077)
    if name==WORK:
        cfg.update(RunAtLoad=True, StartInterval=60)
    else:
        cfg.update(Sockets={'Reader':dict(SockNodeName='127.0.0.1',SockServiceName=str(port),
                                           SockFamily='IPv4',SockType='stream',SockPassive=True)},
                   ThrottleInterval=2)
    return cfg


def write(path,content):
    temp=path.with_name(path.name+'.'+secrets.token_hex(6))
    with temp.open('xb') as f:
        f.write(content)
    temp.replace(path)


def path(name):
    return AGENTS/(name+'.plist')


def check_ours(name):
    if path(name).exists():
        if plistlib.loads(path(name).read_bytes()).get('ProgramArguments')!=job(name,0)['ProgramArguments']:
            raise RuntimeError('A different agent already uses '+name)


def stop(name):
    check_ours(name)
    if path(name).exists():
        service=DOMAIN+'/'+name
        if subprocess.run([CTL,'print',service],capture_output=True).returncode==0:
            subprocess.run([CTL,'bootout',service],check=True)


def install():
    for label in (READ,WORK):
        check_ours(label)
    editions=(('Pulse.html','','Open Pulse.html'),('Pulse-Chat.html','mini','Pulse Mini.html'),
              ('Pulse-Pocket.html','pocket','Pulse Pocket.html'))
    for name,_,_ in editions:
        if b'pulseArchive(' not in (ROOT/'dist'/name).read_bytes():
            raise RuntimeError('Rebuild '+name+' first')
    HOME.mkdir(exist_ok=True,parents=True,mode=0o700)
    AGENTS.mkdir(exist_ok=True,parents=True)
    portfile=HOME/'port'
    if not portfile.exists():
        with socket.socket() as s:
            s.bind(('127.0.0.1',0))
            write(portfile,str(s.getsockname()[1]).encode())
    port=int(portfile.read_text())
    if not (HOME/'access').exists():
        write(HOME/'access',secrets.token_hex(32).encode())
    key=(HOME/'access').read_text()
    for name in (READ,WORK):
        stop(name)
    for file in ('pulse.py','reader.py'):
        write(HOME/file,(ROOT/'mac'/file).read_bytes())
    for name,route,shortcut in editions:
        url='http://127.0.0.1:'+str(port)+'/'+route+'#pulse-'+key
        launcher=('<!doctype html><meta charset="utf-8"><meta name="referrer" content="no-referrer">'
                  '<title>Open Pulse on this Mac</title><p>Opening Pulse on this Mac…</p>'
                  '<script>location.replace('+json.dumps(url)+')</script>').encode()
        app=(ROOT/'dist'/name).read_bytes()
        app=app.replace(b'<head>',b'<head><meta name="pulse-desktop" content="1">',1)
        app=app.replace(b'connect-src https:',b"connect-src 'self' https:",1)
        write(HOME/name,app)
        write(HOME/shortcut,launcher)
    for name in (READ,WORK):
        write(path(name),plistlib.dumps(job(name,port)))
        subprocess.run([CTL,'bootstrap',DOMAIN,str(path(name))],check=True)
    print('Pulse jobs registered. Open',HOME/'Open Pulse.html')
    print('Local port',port)


def main():
    os.umask(0o077)
    cli=argparse.ArgumentParser()
    cli.add_argument('action',choices=['install','remove'])
    opt=cli.parse_args()
    if opt.action=='install':
        install()
    else:
        for name in (WORK,READ):
            stop(name)
            if path(name).exists():
                path(name).unlink()
        print('Jobs removed. Data and launcher retained at',HOME)


if __name__=='__main__':
    main()
