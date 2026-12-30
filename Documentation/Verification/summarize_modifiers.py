"""Summarize the last completed TM12 profile block in an Unreal log."""
import csv
import json
import math
import re
import statistics
import sys
from pathlib import Path


def summarize(rows, threshold):
    def series(key):
        return sorted(float(row[key]) for row in rows)
    def p95(values):
        return values[math.ceil(len(values)*.95)-1]
    gpu = series('GPUTime')
    frame = series('FrameTime')
    game = series('GameThreadTime')
    if not rows or min(gpu) <= 0 or min(frame) <= 0:
        raise ValueError('Missing valid GPU or frame timings')
    return [round(v,3) for v in (statistics.median(frame),p95(frame),max(frame),sum(t>threshold for t in frame),
            statistics.median(gpu),p95(gpu),statistics.median(game),p95(game),max(game),
            statistics.median(series('GPUMem/LocalUsedMB')),statistics.median(series('PhysicalUsedMB')))]


def report(log, folder):
    config = json.loads(Path(__file__).with_name('TM_12.json').read_text(encoding='utf-8'))
    p = config['profile']
    text = log.read_text(encoding='utf-8',errors='replace').rsplit('TM12 started profile',1)[1]
    text, _ = text.split('TM12 finished profile success=True',1)
    blocks = text.split('TM12 capture ')[1:]
    if len(blocks) != len(p['passes']):
        raise ValueError('Unexpected capture count')
    groups = {}
    out = csv.writer(sys.stdout,lineterminator='\n')
    out.writerow(['capture','variant','phase','frames','frame50','frame95','max','over_threshold','GPU50',
                  'GPU95','game50','game95','gameMax','localGPU_MB','physical_MB','grid_MiB','collisionMesh_MiB',
                  'cookCount','cookTotal_ms'])
    for i, block in enumerate(blocks):
        variant = p['passes'][i]
        assert block.startswith(f'{i} {variant} ')
        grids, edited, pixels = map(int,re.search(r'grids=\((\d+), (\d+), (\d+)\)',block).groups())
        assert grids == config['expected_grids'] and bool(edited) == (variant != 'base')
        filename, = re.findall(r'Capture Ended.*[/\\]([^/\\\r\n]+\.csv)',block)
        memory = re.search(r'Collision mesh buffers\s+\|\s*([\d.]+) MiB',block)[1]
        a,b = re.findall(r'CollisionCooking +\| Count:\s*(\d+).*Total:\s*([\d.]+) ms',block)
        totals = [int(b[0])-int(a[0]),round(float(b[1])-float(a[1]),3)]
        with (folder/filename).open(encoding='utf-8-sig',newline='') as stream:
            data = list(csv.reader(stream))
        end = p['lead']+2*p['leg_frames']
        assert len(data) == end+p['tail']+3 and data[-1][0]=='[HasHeaderRowAtEnd]'
        rows = [dict(zip(data[-2],row)) for row in data[1:-2]]
        for phase,batch in (('still',rows[slice(*p['still'])]),('move',rows[p['lead']:end])):
            out.writerow([filename,variant,phase,len(batch),*summarize(batch,p['spike_ms']),
                          round(pixels*16/2**20,3),memory,*(totals if phase=='move' else ['',''])])
            groups.setdefault((phase,variant),[]).extend(batch)
    for (phase,variant),batch in sorted(groups.items()):
        out.writerow(['pooled',variant,phase,len(batch),*summarize(batch,p['spike_ms']),'','','',''])


if __name__ == '__main__':
    report(Path(sys.argv[1]), Path(sys.argv[2]))
