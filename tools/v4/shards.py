"""Download SHA-256 pinned Parquet files without running dataset scripts."""

import hashlib
import json
from pathlib import Path
import time
from urllib.parse import quote
import requests

PLAN = json.loads(Path(__file__).with_name("shards.json").read_text())


def download(spec, cache):
    cache = Path(cache)
    cache.mkdir(parents=True, exist_ok=True)
    out = cache / (spec["name"] + ".parquet")
    if out.exists() and out.stat().st_size == spec["size"]:
        with out.open("rb") as f:
            h = hashlib.sha256()
            for buf in iter(lambda: f.read(1 << 20), b""):
                h.update(buf)
            if h.hexdigest() == spec["digest"]:
                return out
    url = (
        "https://huggingface.co/datasets/"
        + spec["dataset"]
        + "/resolve/"
        + spec["sha"]
        + "/"
        + quote(spec["file"])
    )
    for attempt in range(3):
        try:
            tmp = out.with_suffix(".partial")
            h = hashlib.sha256()
            with requests.get(url, stream=True, timeout=(12, 40)) as r:
                r.raise_for_status()
                with tmp.open("wb") as f:
                    for buf in r.iter_content(1 << 20):
                        if f.tell() + len(buf) > spec["size"]:
                            raise ValueError("Oversized shard")
                        f.write(buf)
                        h.update(buf)
            if h.hexdigest() != spec["digest"]:
                raise ValueError("Wrong shard hash")
            tmp.replace(out)
            return out
        except Exception as e:
            if attempt == 2:
                raise RuntimeError(spec["name"] + " " + type(e).__name__) from None
            time.sleep(2**attempt)


if __name__ == "__main__":
    import concurrent.futures as cf
    import sys

    def fetch(s):
        p = download(s, "build/v4/cache")
        print(s["name"], p.stat().st_size, flush=True)

    with cf.ThreadPoolExecutor(3) as workers:
        list(workers.map(fetch, [s for s in PLAN if s["name"] in sys.argv[1:]]))
