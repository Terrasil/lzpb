from pathlib import Path
import csv,tarfile,hashlib,zipfile,shutil
def sha(data): return hashlib.sha256(data).hexdigest()
dest=Path(__file__).resolve().parents[2]/'results/v11'
dest.mkdir(exist_ok=True,parents=True)
files='dickens mozilla mr nci ooffice osdb reymont samba sao webster xml x-ray'.split()
assert sha(Path('silesia.tar').read_bytes())=='a667bac80089b3d04d5496772149e632f0758974b0579d743cd8d6e5e0d63eb2'
Path('data').mkdir(exist_ok=True)
assert sha(Path('silesia.zip').read_bytes())=='0626e25f45c0ffb5dc801f13b7c82a3b75743ba07e3a71835a41e3d9f63c77af'
total=0
with tarfile.open('silesia.tar') as tf,zipfile.ZipFile('silesia.zip') as z,open(dest/'manifest.csv','w',newline='') as f:
    w=csv.writer(f)
    w.writerow(['group','file','source','size','sha256'])
    assert sorted(tf.getnames())==sorted(files)==sorted(z.namelist())
    for name in files:
        b=z.read(name)
        assert b==tf.extractfile(name).read()
        total+=len(b)
        w.writerow(['silesia256',name,'silesia.zip',len(b),sha(b)])
        (Path('data')/name).write_bytes(b)
    assert total==211938580
    p=Path('silesia.tar')
    w.writerow(['tar512',p.name,'silesia.tar.gz',p.stat().st_size,sha(p.read_bytes())])
    items={'Perl':'/usr/bin/perl','SQLite':'/usr/lib/x86_64-linux-gnu/libsqlite3.so.0.8.6','Font':'/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf','PROJ':'/usr/share/proj/proj.db','Docs':'/usr/share/vim/vim91/doc/version9.txt','MIME':'/usr/share/mime/packages/freedesktop.org.xml'}
    for name,src in items.items():
        p=Path('data')/name
        if not p.exists():shutil.copyfile(src,p)
        w.writerow(['other256',name,src,p.stat().st_size,sha(p.read_bytes())])
    for name in ['photo_upscaled.bc7','brick_upscaled.bc7','terrain_procedural.bc7']:
        src=Path('work/bc7')/name
        assert src.stat().st_size==8294400
        shutil.copyfile(src,Path('data')/name)
        w.writerow(['bc7',name,str(src),src.stat().st_size,sha(src.read_bytes())])
print('All 22 inputs prepared. Silesia ZIP and TAR payloads agree.')
