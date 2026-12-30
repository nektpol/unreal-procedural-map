"""Summarize the last complete CO04 run from Unreal logs and its matched CSV captures."""
import argparse
import csv
import json
import math
from pathlib import Path
import re
from statistics import median

folder = Path(__file__).resolve().parent
plan = json.loads((folder/"CO_04.json").read_text())
cfg = json.loads((folder/plan["workload"]).read_text())
p = cfg["profile"]
parser = argparse.ArgumentParser()
parser.add_argument("saved", type=Path, help="Project Saved directory")
parser.add_argument("--out", type=Path, required=True)
args = parser.parse_args()
log = (args.saved/"Logs/StoneToSpace.log").read_text(encoding="utf-8-sig",errors="replace")
assert "TM12 finished profile success=True" in log
log = log.rsplit("TM12 started profile",1)[1]
assert "TM12 finished profile success=True" in log
runs = re.split(r"CO04 pass \d+ ",log.split("TM12 finished profile success=True")[0])[1:]
assert len(runs) == len(plan["passes"])
results, edits, travel = [], [], []

def read_mib(block, name):
    return float(re.search(name+r"\s+\|\s+(?:Current:\s+)?([\d.]+) MiB",block)[1])

def memory(block):
    return [read_mib(block,k) for k in ("Collision mesh buffers","Collision worker input","Collision results")]

def scope(block, key):
    m = re.search(key+r"\s+\| Count:\s+(\d+).*?Total:\s+([\d.]+) ms",block)
    return int(m[1]),float(m[2])

def p95(values):
    return sorted(values)[math.ceil(len(values)*.95)-1]

def save(name, rows):
    with (args.out/name).open("w",newline="",encoding="utf-8") as file:
        w = csv.DictWriter(file,fieldnames=rows[0])
        w.writeheader()
        w.writerows(rows)

for index,block in enumerate(runs):
    mode = block.split()[0]
    assert mode == plan["passes"][index] and f"CO04 done {index}" in block
    info = dict(run=index, mode=mode)
    row = info.copy()
    parts = re.split(r"CO04 (?:snapshot )?(\w+)\r?\n",block)
    snaps = dict(zip(parts[1::2],parts[2::2]))
    for phase in ["base","graded","settled","clean"]:
        text = snaps[phase]
        row[phase+"_mesh_mib"] = memory(text)[0]
        row[phase+"_triangles"] = int(re.search(r"Collision triangles: (\d+)",text)[1])
    row["clean_async"] = int(re.search(r"Active async payloads: (\d+)",snaps["clean"])[1])
    assert row["clean_async"] == 0
    samples = [memory(s) for s in snaps["memory"].split("========== PWG MEMORY ==========")[1:]]
    row["sampled_mesh_mib"] = max(s[0] for s in samples)
    row["sampled_payload_mib"] = round(max(sum(s[1:]) for s in samples),3)
    row["sampled_combined_mib"] = round(max(map(sum,samples)),3)
    row["initial_ms"] = float(re.search(r"CO04 initial_ms=([\d.]+)",block)[1])
    times = {}
    for kind,offset,ms,peak in re.findall(r"TM12 (road|channel) shift=(-?\d+) .*?ready_ms=([\d.]+) peak_interval_ms=([\d.]+)",block):
        times.setdefault(kind,[]).append(float(ms))
        edits.append(dict(**info,edit=kind,offset_cm=offset,ready_ms=float(ms),peak_ms=float(peak)))
    assert len(times["road"]) == len(cfg["road_raise_cm"]) and len(times["channel"]) == len(cfg["shifts_cm"])
    for kind,begin,end in [("channel","channel","shifted"),("road","mixed","graded"),("travel","travel","return")]:
        for op,label in [("CollisionGeneration","worker_mesh"),("CollisionCooking","gt_cook_scope"),("ChunkCollisionStateUpdate","gt_state")]:
            a,b = scope(snaps[begin],op),scope(snaps[end],op)
            assert b[0]>=a[0] and b[1]>=a[1]
            row[f"{kind}_{label}_count"] = b[0]-a[0]
            row[f"{kind}_{label}_ms"] = round(b[1]-a[1],3)
    filename = re.search(r"Capture Ended.*[/\\]([^/\\\n\r]+\.csv)",block)[1]
    with (args.saved/"Profiling/CSV"/filename).open(encoding="utf-8-sig") as file:
        rows = list(csv.reader(file))
    header = rows[-2] if rows[-2][0]=="EVENTS" else rows[0]
    frames = rows[1:-2]
    assert len(frames)==p["lead"]+2*p["leg_frames"]+p["tail"]
    for f,values in enumerate(frames):
        if p["lead"]<=f<p["lead"]+2*p["leg_frames"]:
            travel.append(dict(**info,frame=f,**{k:float(values[header.index(k)]) for k in ("FrameTime","GameThreadTime","GPUTime")}))
    results.append(row)

args.out.mkdir(parents=True,exist_ok=True)
save("CO_04.csv",results)
save("CO_04_edits.csv",edits)
save("CO_04_travel.csv",travel)
for mode in dict.fromkeys(plan["passes"]):
    group = [r for r in results if r["mode"]==mode]
    print(mode, "initial", median(r["initial_ms"] for r in group))
    for kind in ("channel","road"):
        items = [e for e in edits if e["mode"]==mode and e["edit"]==kind]
        print(kind,"median, worst gap, updates/s",median(e["ready_ms"] for e in items),
              max(e["peak_ms"] for e in items),round(1000*len(items)/sum(e["ready_ms"] for e in items),2))
    moving = [e for e in travel if e["mode"]==mode]
    print("moving p95 frame, GT, GPU, max, spikes",*[p95([e[k] for e in moving]) for k in ("FrameTime","GameThreadTime","GPUTime")],
          max(e["FrameTime"] for e in moving),sum(e["FrameTime"]>p["spike_ms"] for e in moving))
