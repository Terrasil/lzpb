"""Count actual selected block types in the preparation cache."""
import csv,struct,hashlib
from collections import Counter
from pathlib import Path

dest = Path(__file__).resolve().parents[2] / 'results/v11'
with (dest/'manifest.csv').open() as f:
    files=list(csv.DictReader(f))
fields='raw fill palette4 sparse fixed_lz compact_lz short_lz delta_mask for32 sparse2 periodic'.split()
extra='paired local_offsets packed7 patch entropy huff_codes huff_high huff_literals copy16 copy32 copy64'.split()
with (dest/'modes.csv').open('w',newline='') as f:
    w=csv.writer(f)
    w.writerow(['file','codec','blocks','packed_bytes']+fields+extra)
    for row in files:
        name=row['file']
        p=Path(name) if row['group']=='tar512' else Path('data')/name
        assert hashlib.sha256(p.read_bytes()).hexdigest()==row['sha256']
        for label in ['v0.10.2','Balanced','GoalFast','GoalUltra','Dense','UltraDense','Selective']:
            counts=Counter()
            total=blocks=0
            with (Path('work/packed')/name/label).open('rb') as cache:
                while header:=cache.read(4):
                    length=struct.unpack('=I',header)[0]
                    block=cache.read(length)
                    assert len(block)==length
                    total+=length
                    blocks+=1
                    m=block[0]
                    if m<11: counts[fields[m]]+=1
                    elif 240<=m<=243:
                        counts['paired']+=1
                        counts['local_offsets']+=block[1]//4>=12
                        counts['packed7']+=m&1
                        counts['patch']+=bool(m&2)
                        counts['copy'+str(16<<(block[1]%4))]+=1
                    else:
                        assert m==244
                        counts['entropy']+=1
                        counts['packed7']+=bool(block[2]&16)
                        for i,c in enumerate(['huff_codes','huff_high','huff_literals']):
                            counts[c]+=bool(block[2]&(1<<i))
            w.writerow([name,label,blocks,total]+[counts[k] for k in fields+extra])
