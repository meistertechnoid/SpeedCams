"""Run update and rollback commands in a disposable tree with simulated mounts."""
from pathlib import Path
import tempfile,subprocess,re,zipfile,hashlib,os
base=Path(__file__).resolve().parents[1]/'build'
shell='C:/Program Files/Git/bin/bash.exe' if os.name=='nt' else '/bin/sh'
with tempfile.TemporaryDirectory() as work:
    root=Path(work)
    usb=root/'mnt/umass00100t7'
    with zipfile.ZipFile(base/'SpeedCam-0.6.1-USB.zip') as archive:
        archive.extractall(usb)
    source=usb/'SpeedCam-0.6.1'
    for row in (source/'SHA256SUMS').read_text().splitlines():
        digest,name=row.split()
        assert hashlib.sha256((source/name).read_bytes()).hexdigest()==digest
    p=root/'opt/hmi/ID5/data/ro/Plugins/SpeedCam'
    p.mkdir(parents=True)
    lib=p/'libSpeedCam.so'
    with zipfile.ZipFile(base/'SpeedCam-0.6.0-USB.zip') as archive:
        old=archive.read(lib.name)
        lib.write_bytes(old)
        for f in (source/'plugin').iterdir():
            if f.name==lib.name: continue
            if f.suffix=='.zip':
                import io
                a=zipfile.ZipFile(io.BytesIO(archive.read(f.name)))
                b=zipfile.ZipFile(io.BytesIO(f.read_bytes()))
                assert {n:a.read(n) for n in a.namelist()}=={n:b.read(n) for n in b.namelist()}
            else: assert f.read_bytes()==archive.read(f.name)
    blocks=re.findall(r'~~~sh\n(.*?)~~~',(source/'UPDATE-0.6.1.md').read_text('utf8'),re.S)
    def run(*idx):
        script='set -eu\nmount() { :; }\nsync() { :; }\n'
        commands='\n'.join(blocks[0].splitlines()[:4])+'\n'+''.join(blocks[i] for i in idx)
        commands=commands.replace('"$D/nbt-speedcamsd" --check','test -s')
        commands=re.sub(r'([= ])/(mnt|opt)/',r'\1$PWD/\2/',commands)
        subprocess.run([shell,'-s'],cwd=root,input=(script+commands).encode(),check=True,stdout=subprocess.DEVNULL)
    run(1,2)
    assert lib.read_bytes()==(source/'plugin'/lib.name).read_bytes()
    for f in ('nbt-speedcamsd','cameras.txt'):
        assert (root/'opt/speedcam'/f).read_bytes()==(source/f).read_bytes()
    run(4)
    assert lib.read_bytes()==old and not (root/'opt/speedcam').exists()
    print('0.6.1 update and rollback OK')
