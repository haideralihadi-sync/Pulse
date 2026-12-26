"""Google Colab MCP runner. Operates on a single newly allocated Pulse GPU."""

from pathlib import Path
import argparse
import base64
import concurrent.futures as cf
import hashlib
import json
import re
import struct
import sys
import time
import uuid

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from colab_reader import rpc, transfer, ROOT

OUT = ROOT / "build/v4"
STATE = OUT / "runtime.json"
FILES = ("train.py", "model.py", "stream_data.py", "corpus.py", "shards.py", "shards.json")


def save(job):
    STATE.write_text(json.dumps(job, indent=2) + "\n")


def execute(client, job, code):
    result = rpc(
        client, "execute_code", session=job["session"], code=code, executionId=str(uuid.uuid4())
    )
    if result.get("executionError"):
        err = result["executionError"]
        print(str(err)[:1000])
        raise RuntimeError("Colab execution error")
    return result.get("stdout", "")


def allocate(client, choices):
    if STATE.exists():
        raise ValueError("V4 already has a runtime record")
    available = [
        s["key"] for s in rpc(client, "list_runtime_specs")["runtimeSpecs"] if s.get("eligible")
    ]
    for gpu in choices:
        spec = dict(variant="VARIANT_GPU", accelerator=gpu, shape="SHAPE_STANDARD")
        if spec not in available:
            continue
        if rpc(client, "list_runtimes").get("runtimes"):
            raise ValueError("An existing runtime is active")
        try:
            result = rpc(
                client, "create_runtime", runtime={"runtimeSpec": spec}, requestId=str(uuid.uuid4())
            )
        except RuntimeError as e:
            print(gpu, str(e), flush=True)
            if not any(
                t in str(e)
                for t in ["RESOURCE_EXHAUSTED", "UNAVAILABLE", "FAILED_PRECONDITION", "failed (200)"]
            ):
                raise
            continue
        job = dict(name=result["name"], id="pulse4-" + uuid.uuid4().hex, gpu=gpu)
        save(job)
        print("Allocated", gpu, flush=True)
        return job
    raise RuntimeError("No eligible GPU available")


def connection(client, job):
    return rpc(client, "get_runtime", name=job["name"])["connectionInfo"]


def preflight(expected):
    """Permit only reviewed training files, before incurring allocation costs."""
    if not expected or not re.fullmatch("[0-9a-f]{64}", expected):
        raise ValueError("Supply --public-seed-sha256 after reviewing the public seed")
    for directory, names, limit in (
        (HERE, FILES, 65536),
        (OUT, ["seed.json", "merges.bin", "tokenizer.json", "seed.npz"], 12 << 20),
    ):
        for name in names:
            p = directory / name
            if p.is_symlink() or not p.is_file() or p.stat().st_size > limit:
                raise ValueError("Unexpected training input " + name)
    meta = json.loads((OUT / "seed.json").read_text())
    for name in ["seed.npz", "tokenizer.json", "merges.bin"]:
        digest = hashlib.sha256((OUT / name).read_bytes()).hexdigest()
        if digest != meta["hashes"][name] or (name == "seed.npz" and digest != expected):
            raise ValueError("Unverified input " + name)


def setup(client, job):
    if "session" not in job:
        job["session"] = rpc(client, "create_session", parent=job["name"], sessionId=job["id"])["name"]
        save(job)
    print(
        execute(
            client,
            job,
            f"""from pathlib import Path
import subprocess,sys,os
base=Path('/content/{job['id']}')
base.mkdir(exist_ok=True)
import torch,tokenizers,pyarrow
print(torch.cuda.get_device_name(0),torch.__version__,tokenizers.__version__,pyarrow.__version__)
""",
        ),
        flush=True,
    )
    info = connection(client, job)
    files = {name: (HERE / name).read_text() for name in FILES}
    files.update({name: (OUT / name).read_text() for name in ("tokenizer.json", "seed.json")})
    raw = (OUT / "seed.npz").read_bytes()
    if hashlib.sha256(raw).hexdigest() != json.loads(files["seed.json"])["hashes"]["seed.npz"]:
        raise ValueError("Invalid seed")
    for i in range(0, len(raw), 900000):
        files["seed-%03d.b64" % (i // 900000)] = base64.b64encode(raw[i : i + 900000]).decode()

    def put(name):
        transfer(info, "content/" + job["id"] + "/" + name, files[name])

    with cf.ThreadPoolExecutor(4) as ex:
        list(ex.map(put, files))
    print("Uploaded public inputs and trainer", flush=True)
    print(
        execute(
            client,
            job,
            """import base64,hashlib,json
if 'training' in globals() and training.poll() is None:raise RuntimeError('Already running')
if (base/'report.json').exists():raise RuntimeError('Job already complete')
data=b''.join(base64.b64decode(p.read_text()) for p in sorted(base.glob('seed-*.b64')))
assert hashlib.sha256(data).hexdigest()==json.loads((base/'seed.json').read_text())['hashes']['seed.npz']
(base/'seed.npz').write_bytes(data)
training=subprocess.Popen([sys.executable,'-u','train.py'],cwd=base,stdout=(base/'train.log').open('w'),
                          stderr=subprocess.STDOUT,start_new_session=True)
print('Training started',training.pid)
""",
        ),
        flush=True,
    )


def status(client, job):
    print(
        execute(
            client,
            job,
            """import json
print('exit',training.poll() if 'training' in globals() else 'unknown')
for f in ('train.log','feed.log'):
    if (base/f).exists():print((base/f).read_text()[-480:])
p=base/('report.json' if (base/'report.json').exists() else 'progress.json')
if p.exists():
    o=json.loads(p.read_text())
    print(p.name,{k:o.get(k) for k in ('step','seconds','tokens','sources','best','deployed')})
""",
        ),
        flush=True,
    )


def verify():
    report = json.loads((OUT / "report.json").read_text())
    if report["inputs"] != json.loads((OUT / "seed.json").read_text()):
        raise ValueError("Mismatched run")
    if report["deployed"]["answer_loss"] >= report["history"][0]["answer_loss"]:
        raise ValueError("No improvement")
    for name, magic in [("Pulse4.bin", b"PVT4"), ("Pulse4.fp16", b"PVH4")]:
        data = (OUT / name).read_bytes()
        meta = report["exports"][name]
        if (
            len(data) != meta["bytes"]
            or hashlib.sha256(data).hexdigest() != meta["sha256"]
            or data[:28] != struct.pack("<4s6I", magic, 12288, 512, 12, 8, 1344, 512)
        ):
            raise ValueError("Corrupt weights")
        print("Verified", name, len(data), meta["sha256"])
    print(report["device"], report["tokens"], report["deployed"])


def fetch(client, job, snapshot=0):
    from verify import validate_bpe, validate_weights

    info = connection(client, job)
    path = "content/" + job["id"] + "/"
    dest = OUT
    if snapshot:
        dest = OUT / ("snapshot-%d" % snapshot)
        dest.mkdir(exist_ok=True)
        path += dest.name + "/"
    raw = transfer(info, path + "report.json", max_bytes=100000)
    report = json.loads(raw)
    if report["inputs"] != json.loads((OUT / "seed.json").read_text()):
        raise ValueError("Wrong run")
    validate_bpe((OUT / "merges.bin").read_bytes())
    for name in (["Pulse4.bin"] if snapshot else ["Pulse4.bin", "Pulse4.fp16"]):
        meta = report["exports"][name]
        if not 1 <= meta["parts"] <= 28:
            raise ValueError("Unexpected size")

        def get(i):
            key = name + ".%02d" % i
            for trial in range(3):
                try:
                    return transfer(info, path + key, max_bytes=4 << 20)
                except Exception:
                    if trial == 2:
                        raise
                    time.sleep(2)

        with cf.ThreadPoolExecutor(4) as ex:
            data = b"".join(ex.map(get, range(meta["parts"])))
        if hashlib.sha256(data).hexdigest() != meta["sha256"]:
            raise ValueError("Bad hash")
        if name == "Pulse4.bin":
            validate_weights(data)
        (dest / name).write_bytes(data)
        print("Saved", name, flush=True)
    (dest / "report.json").write_bytes(raw)
    if snapshot:
        return
    verify()
    job["verified"] = hashlib.sha256(raw).hexdigest()
    save(job)


def release(client, job):
    verify()
    if job.get("verified") != hashlib.sha256((OUT / "report.json").read_bytes()).hexdigest():
        raise ValueError("Results must be verified first")
    sessions = rpc(client, "list_sessions", parent=job["name"]).get("sessions", [])
    if any((s if isinstance(s, str) else s["name"]) != job["session"] for s in sessions):
        raise ValueError("Another session present")
    if sessions:
        rpc(client, "delete_session", name=job["session"])
    if rpc(client, "list_sessions", parent=job["name"]).get("sessions"):
        raise ValueError("Sessions active")
    rpc(client, "delete_runtime", name=job["name"])
    for _ in range(12):
        if not any(r["name"] == job["name"] for r in rpc(client, "list_runtimes").get("runtimes", [])):
            job["released"] = True
            save(job)
            print("Confirmed GPU released")
            return
        time.sleep(3)
    raise RuntimeError("Release not confirmed")


def watch(client, job, cleanup):
    # Keep durable, independently checked snapshots in case the VM disappears.
    failures = 0
    while True:
        try:
            state = json.loads(
                execute(
                    client,
                    job,
                    """import json
p=base/'progress.json'
o=json.loads(p.read_text()) if p.exists() else {}
print(json.dumps(dict(exit=training.poll(),done=(base/'report.json').exists(),
                      step=o.get('step'),seconds=o.get('seconds'),backup=o.get('backup'),
                      tokens=o.get('tokens'),best=o.get('best'))))
""",
                )
            )
            print(state, flush=True)
            if state["done"]:
                fetch(client, job)
                break
            if state["exit"] is not None:
                status(client, job)
                raise SystemExit("Trainer exited early. Preserve runtime for recovery.")
            step = state["backup"]
            if step and not (OUT / ("snapshot-%d" % step) / "report.json").exists():
                fetch(client, job, int(step))
                print("Checked backup", step, flush=True)
            failures = 0
        except Exception as exc:
            failures += 1
            print("Monitor retry", failures, type(exc).__name__, flush=True)
            if failures >= 5:
                raise
        time.sleep(12 if failures or (state.get("seconds") or 0) > 1690 else 48)
    if cleanup:
        release(client, job)


def main():
    from colab_cli.auth import get_credentials

    ap = argparse.ArgumentParser()
    ap.add_argument("action", choices=["start", "retry", "status", "fetch", "release", "watch"])
    ap.add_argument("--project", required=True)
    ap.add_argument("--use-allowance", action="store_true")
    ap.add_argument("--public-seed-sha256")
    ap.add_argument(
        "--include-nvidia-cc",
        action="store_true",
        help="Use this mix only after accepting the separate NVIDIA data agreement",
    )
    ap.add_argument("--gpu", nargs="+", choices=["A100", "L4", "T4"], default=["A100", "L4", "T4"])
    ap.add_argument("--watch", action="store_true")
    ap.add_argument("--release-after-verification", action="store_true")
    args = ap.parse_args()
    if args.action in ("start", "retry"):
        if not args.include_nvidia_cc:
            raise ValueError("This recipe requires the NVIDIA training agreement")
        preflight(args.public_seed_sha256)
    with get_credentials() as client:
        client.headers["x-goog-user-project"] = args.project
        if args.action == "start":
            if not args.use_allowance:
                raise ValueError("Explicit allowance approval required")
            job = allocate(client, args.gpu)
        else:
            job = json.loads(STATE.read_text())
        if job.get("released") or not re.fullmatch(r"pulse4-[a-f0-9]{32}", job["id"]):
            raise ValueError("No active V4 job")
        if args.action != "watch":
            {"start": setup, "retry": setup, "status": status, "fetch": fetch, "release": release}[
                args.action
            ](client, job)
        if args.action == "watch" or (args.watch and args.action in ("start", "retry")):
            watch(client, job, args.release_after_verification)


if __name__ == "__main__":
    main()
