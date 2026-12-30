"""Pass the eight UE CSV captures in chronological order."""
import csv
import math
import statistics
import sys
from pathlib import Path


def summarize(rows):
    def series(key):
        return sorted(float(row[key]) for row in rows)
    def p95(values):
        return values[math.ceil(len(values)*.95)-1]
    gpu = series('GPUTime')
    frame = series('FrameTime')
    assert min(gpu)>0 and min(frame)>0
    return [round(v,3) for v in (statistics.median(gpu),p95(gpu),statistics.median(frame),
            p95(frame),max(frame),sum(t>50 for t in frame),statistics.median(series('GameThreadTime')),
            statistics.median(series('GPUMem/LocalUsedMB')),statistics.median(series('PhysicalUsedMB')))]


def report(files):
    order = [16,6,6,16,6,16,16,6]
    if len(files) != len(order):
        raise ValueError('Expected exactly eight 510-frame captures in pass order')
    groups = {}
    output = csv.writer(sys.stdout,lineterminator='\n')
    output.writerow(['capture','slices','phase','frames','GPU50','GPU95','Frame50','Frame95','Max','Over50','Game50','LocalGPU_MB','Physical_MB'])
    for filename,slices in zip(files,order):
        with open(filename,encoding='utf-8-sig',newline='') as stream:
            data = list(csv.reader(stream))
        # UE appends counters as they first appear and writes the final header at the end.
        assert len(data)==513 and data[-1][0]=='[HasHeaderRowAtEnd]'
        rows = [dict(zip(data[-2],row)) for row in data[1:511]]
        for phase,batch in (('still',rows[20:110]),('move',rows[120:480])):
            output.writerow([Path(filename).stem,slices,phase,len(batch),*summarize(batch)])
            groups.setdefault((phase,slices),[]).extend(batch)
    for (phase,slices),batch in sorted(groups.items()):
        output.writerow(['pooled',slices,phase,len(batch),*summarize(batch)])


if __name__ == '__main__':
    report(sys.argv[1:])
