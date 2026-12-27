#!/usr/bin/env python3
"""Repeat warm-cache measurements against two builds in the same environment.
No benchmark touches user files. Use the same Qt, Release flags and hardware.
"""
import argparse
import ctypes
import json
import os
import pathlib
import platform
import statistics
import subprocess
import tempfile
import time

p = argparse.ArgumentParser()
p.add_argument("--baseline-model", required=True)
p.add_argument("--candidate-model", required=True)
p.add_argument("--baseline-app", required=True)
p.add_argument("--candidate-app", required=True)
p.add_argument("--output", required=True)
p.add_argument("--workdir", default=".")
p.add_argument("--model-repeats", type=int, default=5)
p.add_argument("--gui-repeats", type=int, default=3)
a = p.parse_args()

versions = {"teste2": (a.baseline_model, a.baseline_app), "teste3": (a.candidate_model, a.candidate_app)}
def mem(pid):
    fields = {}
    for line in pathlib.Path(f"/proc/{pid}/smaps_rollup").read_text().splitlines():
        if line.startswith(("Rss:", "Pss:")):
            key, value, _ = line.split()
            fields[key[:-1].lower() + "_kib"] = int(value)
    return fields


def gui(app, directory, env):
    start = time.monotonic()
    process = subprocess.Popen([app, str(directory)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    try:
        time.sleep(3)
        if process.poll() is not None:
            raise RuntimeError(process.stderr.read().decode(errors="replace"))
        memory = mem(process.pid)
        clock_id = ctypes.c_int()
        code = ctypes.CDLL(None).clock_getcpuclockid(process.pid, ctypes.byref(clock_id))
        if code: raise OSError(code, os.strerror(code))
        clock = clock_id.value
        cpu_start, process_start = time.monotonic(), time.clock_gettime_ns(clock)
        time.sleep(4)
        cpu_ns = time.clock_gettime_ns(clock) - process_start
        elapsed = time.monotonic() - cpu_start
        memory["idle_cpu_pct"] = cpu_ns / 1e9 / elapsed * 100
        memory["idle_interval_s"] = elapsed
        memory["elapsed_s"] = time.monotonic() - start
        return memory
    finally:
        process.terminate()
        _, stderr = process.communicate(timeout=10)
        messages = stderr.decode(errors="replace")
        if any(x in messages for x in ("ReferenceError:", "TypeError:", "Cannot assign", "failed to load component", "is not a type")):
            raise RuntimeError(messages)

result = {"method": {"release": True, "cache": "warm; same fixture; alternating order",
    "model_repeats": a.model_repeats, "gui_repeats": a.gui_repeats,
    "model": "request duration, first count>0, all rows, total of 13 filters, same-mount move of separate directory",
    "gui": "offscreen/software, default grid, wait 3s then smaps_rollup and 4s process CPU clock; percent of one core",
    "host": platform.platform(), "debian": pathlib.Path("/etc/debian_version").read_text().strip(),
    "cpu_count": os.cpu_count(),
    "cpu_model": next((line.split(":", 1)[1].strip() for line in pathlib.Path("/proc/cpuinfo").read_text().splitlines() if line.startswith("model name")), "unknown"),
    "filesystem": subprocess.check_output(["findmnt", "-n", "-o", "FSTYPE", "-T", a.workdir], text=True).strip()},
    "samples": {}, "medians": {}}
with tempfile.TemporaryDirectory(prefix="fine-perf-", dir=a.workdir) as temp:
    root = pathlib.Path(temp).resolve()
    for n in (1000, 10000):
        folder = root / f"files-{n}"
        source = root / f"move-{n}"
        dest = root / f"dest-{n}"
        for path in (folder, source, dest):
            path.mkdir()
        for i in range(n):
            filename = f"file_{i:05d}.txt"
            for path in (folder, source):
                (path / filename).write_bytes(b"x" * 64)
        # Warm directory and metadata cache using the same paths for both builds.
        for path in (folder, source):
            for entry in path.iterdir(): entry.stat()
        buckets = {version: {"model": [], "gui": []} for version in versions}
        result["samples"][str(n)] = buckets
        for mode, repeats in (("model", a.model_repeats), ("gui", a.gui_repeats)):
            for i in range(repeats):
                order = list(versions)
                if i % 2: order.reverse()
                for version in order:
                    with tempfile.TemporaryDirectory(prefix="xdg-", dir=root) as session:
                        session = pathlib.Path(session)
                        env = os.environ.copy()
                        for key, name in (("HOME", "home"), ("XDG_CONFIG_HOME", "config"),
                                          ("XDG_DATA_HOME", "data"), ("XDG_CACHE_HOME", "cache"),
                                          ("XDG_RUNTIME_DIR", "runtime")):
                            path = session / name
                            path.mkdir(mode=0o700)
                            env[key] = str(path)
                        env.update(QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                                   LC_ALL="C.UTF-8")
                        if mode == "model":
                            exe = versions[version][0]
                            sample = json.loads(subprocess.check_output(
                                [exe, str(folder), str(source), str(dest), str(n)], env=env, text=True, timeout=90))
                        else:
                            sample = gui(versions[version][1], folder, env)
                        buckets[version][mode].append(sample)
                        print(n, mode, version, i + 1, json.dumps(sample), flush=True)
        result["medians"][str(n)] = {}
        for version, samples in buckets.items():
            combined = {}
            for mode, rows in samples.items():
                for key, value in rows[0].items():
                    if isinstance(value, (int, float)):
                        combined[mode + "_" + key] = statistics.median(r[key] for r in rows)
            result["medians"][str(n)][version] = combined
        pathlib.Path(a.output).write_text(json.dumps(result, indent=2) + "\n")
print(json.dumps(result["medians"], indent=2), flush=True)
