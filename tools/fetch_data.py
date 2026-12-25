"""Fetch only pinned study inputs. Verify bytes before publishing local files."""
from pathlib import Path
import argparse
import hashlib
import http.client
import json
import random
import re
import sys
import tempfile
import urllib.request
import urllib.error
import time

root = Path(__file__).resolve().parents[1]
data = root / 'data/quran'
manifest = json.loads((data / 'manifest.json').read_text())
MAX_BYTES = 12_000_000


def sources(name):
    """Both endpoints must refer to the same immutable Git commit."""
    segment = name == 'segments.tsv'
    base = manifest['segments' if segment else 'corpus']
    match = re.fullmatch(r'https://github\.com/([\w.-]+/[\w.-]+)/tree/([0-9a-f]{40})(/[\w./-]+)?', base)
    if not match or not re.fullmatch(r'[\w-]+\.[a-z]+', name):
        raise ValueError('Unexpected data manifest')
    repo, revision, folder = match.groups()
    path = folder or ''
    if name in ('pickthall.txt', 'word-by-word.txt'):
        path += '/translation'
    path += '/' + ('quran-morphology.txt' if segment else name)
    return (f'https://raw.githubusercontent.com/{repo}/{revision}{path}',
            f'https://cdn.jsdelivr.net/gh/{repo}@{revision}{path}')


def download(name):
    urls = sources(name)
    for attempt in range(4):
        url = urls[attempt % len(urls)]
        delay = 2 ** attempt + random.random()
        try:
            with urllib.request.urlopen(url, timeout=30) as response:
                body = response.read(MAX_BYTES + 1)
                if len(body) > MAX_BYTES:
                    raise ValueError(f'{name} exceeds the size limit')
                return body
        except urllib.error.HTTPError as err:
            err.close()
            if err.code not in (408, 429, 500, 502, 503, 504) or attempt == 3:
                raise
            retry_after = err.headers.get('Retry-After', '') if err.headers else ''
            if retry_after.isdigit():
                delay = max(delay, min(int(retry_after), 30))
            reason = f'HTTP {err.code}'
        except (urllib.error.URLError, TimeoutError, ConnectionError, http.client.IncompleteRead) as err:
            if attempt == 3:
                raise
            reason = type(err).__name__
        print(f'{name}: {reason}, retrying via the alternate source in {delay:.1f}s', file=sys.stderr)
        time.sleep(delay)


def fetch(target):
    target.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=target) as temp:
        for name, expected in manifest['sha256'].items():
            output = target / name
            if output.exists():
                if hashlib.sha256(output.read_bytes()).hexdigest() != expected:
                    raise SystemExit(f'{name} differs from its upstream checksum. Move it aside before retrying.')
                continue
            body = download(name)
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
