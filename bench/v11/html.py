"""Generate the standalone comparison page from the validated CSV results."""
import csv, json, sys
from pathlib import Path
src=Path(__file__).resolve().parents[2]/'results/v11'
def read(name):
    with (src/name).open() as f:
        return list(csv.DictReader(f))
data={}
for r in read('summary.csv')+read('by-file.csv'):
    data.setdefault(r['dataset'],{})[r['codec']]=[float(r[k]) for k in ('MBps','packed_bytes','size_pct','raw_bytes','round_q1','round_q3','blocks','chunk')]
page=Path(__file__).with_name('report.in').read_text(encoding='utf-8')
out=Path(sys.argv[1]) if len(sys.argv)>1 else src/'LZPB-v0.11.0.html'
out.write_text(page.replace('/*DATA*/',json.dumps(data,separators=(',',':'))),encoding='utf-8')
