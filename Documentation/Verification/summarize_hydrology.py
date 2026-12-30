"""Summarize the UE captures identified by verify_hydrology_streaming.py."""
import csv
import json
import sys
import statistics
import math
from pathlib import Path

folder=Path(__file__).parent
config=json.loads((folder/"HY_16.json").read_text())
run=Path(sys.argv[1])
data=json.loads(run.read_text())
header=["pass","stage","phase","frames","frame_p50_ms","frame_p95_ms","max_ms","over50",
        "game_p50_ms","gpu_p50_ms","gpu_p95_ms","physical_MB","local_gpu_MB"]
out=csv.writer(sys.stdout,lineterminator="\n")
out.writerow(header)
groups={}
def row(index,stage,phase,rows):
    def series(k):
        return sorted(float(r[k]) for r in rows)
    def med(k):
        return statistics.median(series(k))
    def p95(k):
        v=series(k)
        return v[math.ceil(.95*len(v))-1]
    f=series("FrameTime")
    assert min(f)>0 and min(series("GPUTime"))>0
    values=[med("FrameTime"),p95("FrameTime"),max(f),sum(t>50 for t in f),med("GameThreadTime"),
            med("GPUTime"),p95("GPUTime"),med("PhysicalUsedMB"),med("GPUMem/LocalUsedMB")]
    out.writerow([index,stage,phase,len(rows),*[round(v,3) for v in values]])
for i,(stage,name) in enumerate(data["captures"]):
    with (run.parent/"CSV"/name).open(encoding="utf-8-sig",newline="") as stream:
        raw=list(csv.reader(stream))
    assert raw[-1][0]=="[HasHeaderRowAtEnd]"
    rows=[dict(zip(raw[-2],r)) for r in raw[1:-2]]
    lead=config["lead_frames"]
    end=lead+2*config["leg_frames"]
    assert len(rows)==end+config["tail_frames"]
    for phase,batch in (("still",rows[config["still_start"]:config["still_end"]]),("travel",rows[lead:end])):
        row(i+1,stage,phase,batch)
        groups.setdefault((stage,phase),[]).extend(batch)
for (stage,phase),batch in sorted(groups.items()):
    row("pooled",stage,phase,batch)
