#!/usr/bin/env python3
"""Compare two Fine executables on the same local image folder (Linux).
No dependencies beyond Python's standard library. Run serially, without
other builds/apps to minimize PSS sharing noise. QT_QUICK_BACKEND=software
makes the offscreen environment explicit; KDE hardware rendering may differ.
"""
import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

def sample(pid):
    values={}
    for line in Path(f"/proc/{pid}/smaps_rollup").read_text().splitlines():
        key=line.split(":",1)[0]
        if key in ("Pss","Pss_Anon"):
            values[key]=int(line.split()[1])/1024
    process = Path(f"/proc/{pid}")
    # Parse after the closing parenthesis of comm; field 3 is index 0.
    stat = (process / "stat").read_text().rsplit(")", 1)[1].split()
    values["cpu_ticks"] = int(stat[11]) + int(stat[12])
    values["fds"] = len(list((process / "fd").iterdir()))
    values["threads"] = len(list((process / "task").iterdir()))
    return values

def run(exe, folder, enabled, scale, duration):
    with tempfile.TemporaryDirectory(prefix="fine-pss-") as home:
        base=Path(home)
        config=base/"config"/"Perspicio"
        config.mkdir(parents=True)
        (config/"Fine.conf").write_text("[view]\nshowThumbnails="+str(enabled).lower()
            +"\niconSize=60\ngridMode=true\n")
        runtime=base/"run"
        runtime.mkdir(mode=0o700)
        env=dict(os.environ, HOME=home, XDG_CONFIG_HOME=str(base/"config"),
                 XDG_DATA_HOME=str(base/"data"), XDG_RUNTIME_DIR=str(runtime),
                 QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                 QT_SCALE_FACTOR=str(scale))
        process=subprocess.Popen([str(exe),str(folder)],env=env,
                                 stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        start=time.monotonic()
        samples=[]
        try:
            while time.monotonic()-start<duration:
                if process.poll() is not None:
                    raise RuntimeError(f"Fine exited {process.returncode}")
                try:
                    values=sample(process.pid)
                    if "Pss" in values:
                        samples.append((time.monotonic()-start,values))
                except (ProcessLookupError,FileNotFoundError):
                    pass
                time.sleep(0.08)
        finally:
            process.terminate()
            try:
                process.wait(4)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        steady_samples=[(t,v) for t,v in samples if t>=duration-min(4.0,duration/2)]
        steady=[v for _,v in steady_samples]
        if len(steady_samples)<2:
            raise RuntimeError("No steady-state PSS samples")
        t0,v0=steady_samples[0]
        t1,v1=steady_samples[-1]
        idle_cpu=100*(v1["cpu_ticks"]-v0["cpu_ticks"])/os.sysconf("SC_CLK_TCK")/(t1-t0)
        return {
            "idle_cpu_percent":round(idle_cpu,3),
            "idle_sample_seconds":round(t1-t0,2),
            "idle_fds_min":min(v["fds"] for v in steady),
            "idle_fds_max":max(v["fds"] for v in steady),
            "idle_threads_min":min(v["threads"] for v in steady),
            "idle_threads_max":max(v["threads"] for v in steady),
            "thumbnails":enabled,"scale":scale,
            "pss_mib":round(statistics.median(v["Pss"] for v in steady),2),
            "peak_sampled_pss_mib":round(max(v["Pss"] for _,v in samples),2),
            "pss_anon_mib":round(statistics.median(v.get("Pss_Anon",0) for v in steady),2)
        }

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline",type=Path)
    parser.add_argument("optimized",type=Path)
    parser.add_argument("folders",type=Path,nargs="+")
    parser.add_argument("--scale",type=float,default=1)
    parser.add_argument("--seconds",type=float,default=6.8)
    args=parser.parse_args()
    if args.seconds<3:
        parser.error("--seconds must be >= 3")
    for folder in args.folders:
        for enabled in (False,True):
            for label,exe in (("baseline",args.baseline),("optimized",args.optimized)):
                result=run(exe.resolve(),folder.resolve(),enabled,args.scale,args.seconds)
                print(json.dumps(dict(version=label,folder=folder.name,**result)),flush=True)
if __name__=="__main__":
    main()
