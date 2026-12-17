"""Validate the 21 release inputs in data/ against the archived SHA-256 manifest."""
import csv
from hashlib import sha256
from pathlib import Path

results = Path(__file__).resolve().parents[2] / 'results'
with (results / 'v11/manifest.csv').open(newline='') as fp:
    rows = [r for r in csv.DictReader(fp) if r['group'] != 'tar512']
if len(rows) != 21:
    raise SystemExit('Expected 21 input files')
for row in rows:
    file = Path('data') / row['file']
    if file.stat().st_size != int(row['size']) or sha256(file.read_bytes()).hexdigest() != row['sha256']:
        raise SystemExit(f'Unexpected input in {file}')
(results / 'v11.1').mkdir(exist_ok=True)
with (results / 'v11.1/manifest.csv').open('w', newline='') as fp:
    writer = csv.DictWriter(fp, fieldnames=rows[0].keys())
    writer.writeheader()
    writer.writerows(rows)
print('Verified all 21 source files.')
