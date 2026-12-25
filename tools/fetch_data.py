"""Fetch only pinned study inputs. Verify bytes before publishing local files."""
from pathlib import Path
import argparse
import hashlib
import json
import tempfile
import urllib.request
import urllib.error
import time

root = Path(__file__).resolve().parents[1]
data = root / 'data/quran'
manifest = json.loads((data / 'manifest.json').read_text())


def fetch(target):
    target.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=target) as temp:
        for name, expected in manifest['sha256'].items():
            output = target / name
            if output.exists():
                if hashlib.sha256(output.read_bytes()).hexdigest() != expected:
                    raise SystemExit(f'{name} differs from its upstream checksum. Move it aside before retrying.')
                continue
            segment = name == 'segments.tsv'
            url = manifest['segments' if segment else 'corpus']
            url = url.replace('github.com/', 'raw.githubusercontent.com/').replace('/tree/', '/')
            if name in ('pickthall.txt','word-by-word.txt'):
                url += '/translation'
            url += '/'+('quran-morphology.txt' if segment else name)
            if not url.startswith('https://raw.githubusercontent.com/') or Path(name).name != name:
                raise ValueError('Unexpected data manifest')
            for retry in range(4):
                try:
                    with urllib.request.urlopen(url,timeout=50) as response:
                        body = response.read(12000000)
                    break
                except urllib.error.HTTPError as err:
                    if err.code not in (500,502,503,504) or retry==3:
                        raise
                    time.sleep(2**(retry+1))
            if hashlib.sha256(body).hexdigest() != expected:
                raise SystemExit(f'{name} failed verification')
            tmp = Path(temp) / name
            tmp.write_bytes(body)
            tmp.replace(output)
            print('Verified',name)


if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--output',type=Path,default=data)
    fetch(parser.parse_args().output)
