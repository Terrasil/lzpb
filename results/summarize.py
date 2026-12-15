import csv, collections, pathlib
root=pathlib.Path(__file__).parent
with (root/'summary.csv').open('w',newline='') as f:
 w=csv.writer(f);w.writerow(['series','subset','chunk_bytes','codec','datasets','ratio_pct','encode_MBps','decode_MBps','decode_change_vs_balanced_pct'])
 for path in sorted(root.glob('*.csv')):
  if not path.name.startswith('benchmark-'):continue
  rows=list(csv.DictReader(path.open()))
  for subset in ('all','real','synthetic'):
   g=collections.defaultdict(list)
   for r in rows:
    real=r['dataset'] in ('ELF-bash','ELF-git','license-text')
    if subset=='real' and not real or subset=='synthetic' and real:continue
    g[(r['chunk_bytes'],r['codec'])].append(r)
   def calc(v):
    n=sum(int(x['input_bytes']) for x in v)
    return (100*sum(int(x['compressed_bytes']) for x in v)/n,n/sum(int(x['input_bytes'])/float(x['encode_MBps']) for x in v),n/sum(int(x['input_bytes'])/float(x['decode_median_MBps']) for x in v))
   for (chunk,codec),v in g.items():
    ratio,enc,dec=calc(v);base=calc(g[(chunk,'te-balanced')])[2]
    w.writerow([path.stem,subset,chunk,codec,len(v),round(ratio,4),round(enc,3),round(dec,3),round((dec/base-1)*100,3)])
