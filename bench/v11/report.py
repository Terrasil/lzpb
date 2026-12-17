"""Recompute the original tables, or the 0.11.1 comparison with --release."""
import sys
import csv
from collections import defaultdict
from pathlib import Path
from statistics import median, quantiles

release = "--release" in sys.argv[1:]
dest = Path(__file__).resolve().parents[2] / ("results/v11.1" if release else "results/v11")
def load(name):
    with (dest / name).open(newline="") as f:
        return list(csv.DictReader(f))

def save(name, rows):
    with (dest / name).open("w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=rows[0].keys())
        w.writeheader()
        w.writerows(rows)

def pct(a, b):
    return round(100 * (a / b - 1), 4)

manifest = load("manifest.csv")
groups = {g:[r['file'] for r in manifest if r['group']==g]
          for g in ['silesia256','other256','bc7','tar512']}
groups['all256'] = [r['file'] for r in manifest if r['group']!='tar512']
if release:
    del groups['tar512']
files = groups['all256']
lengths = {r['file']:int(r['size']) for r in manifest}
codecs = ('v0.10.2 Balanced GoalFast GoalUltra Dense UltraDense Selective LZ4-fast1 LZ4-HC12 '
          'ZXC-1 ZXC-3 ZXC-5 ZXC-6 ZXC-7 ZXC-7-F25 Zstd-1 Zstd-3 Zstd-19 '
          'Batch0 Batch4 Batch16 Batch32').split()
if release:
    codecs = ('Balanced Batch8 LZ4-fast1 LZ4-HC12 ZXC-1 ZXC-3 ZXC-5 ZXC-6 ZXC-7 '
              'Zstd-1 Zstd-3 Zstd-19').split()
meta, sizes, times, positions = {}, {}, defaultdict(dict), defaultdict(set)
rounds = range(1, 12)
for row in load("timing.csv"):
    f, codec = row['file'], row['codec']
    key = f, codec
    r, n, z, chunk, blocks, ns, passes, pos = (int(row[k]) for k in
        ('round','raw_bytes','packed_bytes','chunk','blocks','elapsed_ns','passes','position'))
    assert f in lengths and n==lengths[f] and codec in codecs and r in rounds
    assert (n, chunk, blocks) == meta.setdefault(f, (n, chunk, blocks))
    assert n > 0 and z > 0 and sizes.setdefault(key, z) == z and blocks == (n+chunk-1)//chunk
    assert chunk == (524288 if f=='silesia.tar' else 262144)
    assert ns >= 15000000 and passes > 0 and abs(1000*n*passes/ns-float(row['MBps'])) < 1e-6
    assert r not in times[key] and 1 <= pos <= len(codecs) and pos not in positions[f,r]
    positions[f,r].add(pos)
    times[key][r] = ns / passes
assert len(times) == len(manifest) * len(codecs) and all(len(a)==11 for a in times.values())
assert len(groups['silesia256'])==12 and len(groups['other256'])==6 and len(groups['bc7'])==3
assert sum(meta[f][0] for f in groups['silesia256']) == 211938580
assert sum(meta[f][0] for f in groups['all256']) == 256556010
if not release:
    assert meta['silesia.tar'][0] == 211947520
for f in meta:
    assert all(sizes[f,c]==sizes[f,'Balanced'] for c in codecs if c.startswith('Batch'))
    if not release:
        assert sizes[f,'UltraDense']<=sizes[f,'Dense']<=sizes[f,'Balanced']<=sizes[f,'v0.10.2']
for row in ([] if release else load('modes.csv')):
    assert sizes[row['file'],row['codec']]==int(row['packed_bytes'])
    assert meta[row['file']][2]==int(row['blocks'])
mid = {key: median(t.values()) for key,t in times.items()}

def calc(label, members, codec):
    raw = sum(meta[f][0] for f in members)
    sz = sum(sizes[f,codec] for f in members)
    speed = raw*1000 / sum(mid[f,codec] for f in members)
    pooled = [raw*1000 / sum(times[f,codec][r] for f in members) for r in rounds]
    q1,q2,q3 = quantiles(pooled,n=4,method="inclusive")
    return dict(dataset=label,codec=codec,files=len(members),chunk=meta[members[0]][1],
        blocks=sum(meta[f][2] for f in members), raw_bytes=raw,packed_bytes=sz,
        size_pct=round(100*sz/raw,5), MBps=round(speed,4),round_q1=round(q1,3),
        round_median=round(q2,3),round_q3=round(q3,3)), pooled

def run():
    summary, single, pairs, samples = [], [], [], []
    for f in meta:
        single.extend(calc(f,[f],c)[0] for c in codecs)
    for name,members in groups.items():
        data = {c:calc(name,members,c) for c in codecs}
        for c,(x,v) in data.items():
            summary.append(x)
            samples.extend(dict(dataset=name,codec=c,round=r,MBps=round(rate,5)) for r,rate in enumerate(v,1))
        focus = ('Balanced', 'Batch8') if release else (
            'Balanced','GoalFast','GoalUltra','Dense','UltraDense','Selective','Batch0','Batch4','Batch16','Batch32')
        for c in focus:
            x,v = data[c]
            for ref in codecs:
                if ref==c: continue
                y,w = data[ref]
                faster = {f for f in members if mid[f,c] < mid[f,ref]}
                smaller = {f for f in members if sizes[f,c] < sizes[f,ref]}
                pairs.append(dict(dataset=name,codec=c,reference=ref,
                    speed_change_pct=pct(x['MBps'],y['MBps']),size_change_pct=pct(x['packed_bytes'],y['packed_bytes']),
                    bytes_saved=y['packed_bytes']-x['packed_bytes'],files=len(members),
                    faster_files=len(faster),smaller_files=len(smaller),both_files=len(faster&smaller),
                    faster_rounds=sum(a>b for a,b in zip(v,w)),rounds=len(v)))
    save("by-file.csv",single)
    save("summary.csv",summary)
    save("comparison.csv",pairs)
    save("rounds.csv",samples)
    print("Validated",len(meta),"files,",len(codecs),"decoders,",len(rounds),"rounds.")
    for row in summary:
        if row['dataset']=='silesia256' or row['codec']=='Balanced':
            print(row['dataset'],row['codec'],row['packed_bytes'],row['size_pct'],row['MBps'])
if __name__ == '__main__':
    run()
