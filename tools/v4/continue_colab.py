"""One timed continuation on Colab MCP, with verified snapshots and scoped cleanup."""

import argparse, base64, concurrent.futures as cf, hashlib, json, re, sys, time, uuid
from pathlib import Path
import colab
from colab_reader import rpc, transfer, ROOT
from verify import validate_weights
from release_base import BASE, release

OUT = ROOT / "build/reason"
STATE = OUT / "runtime.json"
HERE = Path(__file__).parent
SOURCES = ("model.py", "restore.py", "corpus.py", "verify.py", "continue_train.py")
sha = lambda raw: hashlib.sha256(raw).hexdigest()


def inputs(expected):
    if not re.fullmatch(r"[0-9a-f]{64}", expected or ""):
        raise ValueError("Review the curriculum before sending")
    base = release()
    files = {}
    for name in SOURCES + ("Pulse4.json", "curriculum.npz", "Pulse4.bin"):
        root = HERE if name in SOURCES else OUT if name == "curriculum.npz" else base
        path = root / name
        if (
            path.is_symlink()
            or not path.is_file()
            or path.stat().st_size
            > (
                45000000
                if name == "Pulse4.bin"
                else 20000000 if name == "curriculum.npz" else 65536
            )
        ):
            raise ValueError(name)
        files[name] = path.read_bytes()
    if (
        sha(files["curriculum.npz"]) != expected
        or sha(files["Pulse4.bin"]) != BASE
        or json.loads(files["Pulse4.json"])["exports"]["Pulse4.bin"]["sha256"] != BASE
    ):
        raise ValueError("Unexpected source")
    return files


def configure(client, job, files):
    if "session" not in job:
        job["session"] = rpc(client, "create_session", parent=job["name"], sessionId=job["id"])[
            "name"
        ]
        colab.save(job)
    execute = lambda code: colab.execute(client, job, code)
    print(
        execute(
            f"""from pathlib import Path
import base64,hashlib,json,torch,sys,subprocess
base=Path('/content/{job["id"]}')
base.mkdir(exist_ok=True)
print(torch.cuda.get_device_name(),torch.__version__)
if 'training' in globals() and training.poll() is None: raise ValueError('Already training')
"""
        ),
        flush=True,
    )
    info = colab.connection(client, job)
    manifest = {name: sha(raw) for name, raw in files.items()}
    prefix = "content/" + job["id"] + "/"
    parts = {}
    for name, data in files.items():
        for i in range(0, len(data), 900000):
            parts[name + ".%03d.b64" % (i // 900000)] = base64.b64encode(
                data[i : i + 900000]
            ).decode()

    def upload(key):
        for trial in range(3):
            try:
                return transfer(info, prefix + key, parts[key])
            except Exception:
                if trial == 2:
                    raise
                time.sleep(2)

    with cf.ThreadPoolExecutor(5) as pool:
        list(pool.map(upload, parts))
    seconds = min(1350, int(job["deadline"] - time.time()) - 210)
    if seconds < 60:
        raise RuntimeError("Too little budget left")
    print(
        execute(
            f"""for key,check in {manifest!r}.items():
    raw=b''.join(base64.b64decode(p.read_text()) for p in sorted(base.glob(key+'.*.b64')))
    if hashlib.sha256(raw).hexdigest()!=check: raise ValueError('Incorrect '+key)
    (base/key).write_bytes(raw)
if (base/'progress.json').exists(): raise ValueError('Training already started')
training=subprocess.Popen([sys.executable,'-u','continue_train.py','--seconds','{seconds}'],cwd=base,stdout=(base/'train.log').open('w'),stderr=subprocess.STDOUT,start_new_session=True)
print('Inputs checked. Training started with {seconds}s cap.')
"""
        ),
        flush=True,
    )


def download(client, job, step):
    if type(step) != int or not 1 <= step <= 8000:
        raise ValueError("Bad step")
    dest = OUT / ("snapshot-%d" % step)
    info = colab.connection(client, job)
    prefix = "content/" + job["id"] + "/" + dest.name + "/"
    data = transfer(info, prefix + "report.json", max_bytes=200000)
    report = json.loads(data)
    if (
        report["base_sha256"] != BASE
        or report["selected"]["step"] != step
        or report["curriculum_sha256"] != job["curriculum"]
        or report["parameters"] != 43665408
    ):
        raise ValueError("Mismatched report")
    meta = report["exports"]["Pulse4.bin"]
    if meta["parts"] != 12 or meta["bytes"] != 44021788:
        raise ValueError("Unexpected model size")

    def get(i):
        for trial in range(3):
            try:
                return transfer(info, prefix + "part-%02d" % i, max_bytes=4000000)
            except Exception:
                if trial == 2:
                    raise
                time.sleep(2)

    with cf.ThreadPoolExecutor(5) as pool:
        raw = b"".join(pool.map(get, range(12)))
    if sha(raw) != meta["sha256"] or raw[:4] != b"PVR4":
        raise ValueError("Wrong weights")
    validate_weights(raw)
    dest.mkdir(exist_ok=True)
    (dest / "Pulse4.bin").write_bytes(raw)
    if sha((dest / "Pulse4.bin").read_bytes()) != meta["sha256"]:
        raise ValueError("Local write failed")
    (dest / "report.json").write_bytes(data)
    job["saved"] = step
    colab.save(job)
    print("Verified local export", step, meta["sha256"], flush=True)


def cleanup(client, job):
    if not any(r["name"] == job["name"] for r in rpc(client, "list_runtimes").get("runtimes", [])):
        print("Runtime already absent", flush=True)
    else:
        sessions = rpc(client, "list_sessions", parent=job["name"]).get("sessions", [])
        if any((s if isinstance(s, str) else s["name"]) != job.get("session") for s in sessions):
            raise RuntimeError("Other sessions present")
        if sessions:
            rpc(client, "delete_session", name=job["session"])
        if rpc(client, "list_sessions", parent=job["name"]).get("sessions"):
            raise RuntimeError("Session still active")
        rpc(client, "delete_runtime", name=job["name"])
        for _ in range(12):
            if not any(
                r["name"] == job["name"] for r in rpc(client, "list_runtimes").get("runtimes", [])
            ):
                break
            time.sleep(3)
        else:
            raise RuntimeError("Check GPU release")
        print("Confirmed GPU released", flush=True)
    job["released"] = True
    colab.save(job)


def monitor(client, job):
    while time.time() < job["deadline"] - 65:
        try:
            status = json.loads(
                colab.execute(
                    client,
                    job,
                    """import json
p=base/'progress.json'
state=json.loads(p.read_text()) if p.exists() else {}
state['exit']=training.poll()
if state['exit']:state['error']=(base/'train.log').read_text()[-1200:]
print(json.dumps(state))""",
                )
            )
            print(status, flush=True)
            step = status.get("backup")
            if step and step != job.get("saved"):
                download(client, job, step)
            if status.get("done") and step and job.get("saved") == step:
                info = colab.connection(client, job)
                data = transfer(info, "content/" + job["id"] + "/history.json", max_bytes=200000)
                if json.loads(data)["best"]["step"] != step:
                    raise ValueError("Mismatched history")
                (OUT / "history.json").write_bytes(data)
                return
            if status["exit"] is not None:
                raise SystemExit("Training process stopped")
        except Exception as e:
            print(
                "Retry",
                type(e).__name__,
                str(e)[:120] if isinstance(e, RuntimeError) else "",
                flush=True,
            )
            if not any(
                r["name"] == job["name"] for r in rpc(client, "list_runtimes").get("runtimes", [])
            ):
                raise RuntimeError("Runtime disappeared") from None
        time.sleep(20)


def main():
    from colab_cli.auth import get_credentials

    ap = argparse.ArgumentParser()
    ap.add_argument("action", choices=["start", "watch", "release"])
    ap.add_argument("--project", required=True)
    ap.add_argument("--curriculum-sha256")
    ap.add_argument("--use-allowance", action="store_true")
    ap.add_argument("--release-on-completion-or-failure", action="store_true")
    args = ap.parse_args()
    colab.OUT, colab.STATE = OUT, STATE
    with get_credentials() as client:
        client.headers["x-goog-user-project"] = args.project
        if args.action == "start":
            files = inputs(args.curriculum_sha256)
            if not args.use_allowance:
                raise ValueError("No allowance authorized")
            start = time.time()
            job = colab.allocate(client, ["A100", "L4", "T4"])
            job.update(
                deadline=start + 1800,
                curriculum=args.curriculum_sha256,
                manifest={k: sha(v) for k, v in files.items()},
            )
            colab.save(job)
        else:
            job = json.loads(STATE.read_text())
            if job.get("released") or not re.fullmatch("pulse4-[a-f0-9]{32}", job["id"]):
                raise ValueError("No active run")
        if args.action == "release":
            cleanup(client, job)
            return
        try:
            if args.action == "start":
                configure(client, job, files)
            monitor(client, job)
        finally:
            if args.release_on_completion_or_failure:
                cleanup(client, job)


if __name__ == "__main__":
    main()
