"""Wall time including a process launch and SQLite access. No user data."""
from pathlib import Path
import os
import statistics
import subprocess
import tempfile
import time

binary = Path(__file__).resolve().parents[1]/'build/pulse-terminal'
with tempfile.TemporaryDirectory() as folder:
    env = dict(os.environ, PULSE_HOME=str(Path(folder).resolve()/'db'), PULSE_ARCHIVE='')
    def run(message):
        return subprocess.check_output([binary, message],env=env, text=True)
    run('Pip is a robin. A robin is a bird. A bird can fly.')
    run('/goal publish')
    run('/needs publish <- verify')
    for name, message, expected in [('graph','Can Pip fly?', 'Inferred'),('plan','/next','Next · verify')]:
        timings = []
        for count in range(51):
            start = time.perf_counter_ns()
            result = run(message)
            timings.append((time.perf_counter_ns()-start)/1e6)
            assert expected in result
        timings = sorted(timings[1:])
        print(f'{name} · 50 verified runs · median {statistics.median(timings):.2f} ms · p95 {timings[47]:.2f} ms')
