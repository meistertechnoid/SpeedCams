"""Exercise the documented USB copy sequence with isolated local paths."""
from pathlib import Path
import tempfile
import zipfile
import os
import subprocess
import re

base = Path(__file__).resolve().parents[1]/'build'
shell = 'C:/Program Files/Git/bin/bash.exe' if os.name=='nt' else '/bin/sh'
with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    usb = root/'mnt/umass01200t7'
    active = root/'opt/hmi/ID5/data/ro/Plugins/SpeedCam'
    active.mkdir(parents=True)
    names = ['libSpeedCam.so','SpeedCam.manifest','SpeedCam.xml','SpeedCam.pba',
             'SpeedCam_ALL_Images.zip','SpeedCam_ALL_Texts.zip']
    names.append('nbt-speedcamsd')
    with zipfile.ZipFile(base/'SpeedCam-0.5.0-r4-USB.zip') as archive:
        old = {name:archive.read(name) for name in names}
        for name,data in old.items():
            (active/name).write_bytes(data)
    with zipfile.ZipFile(base/'SpeedCam-0.6.0-USB.zip') as archive:
        archive.extractall(usb)
        for row in archive.read('SHA256SUMS').decode().splitlines():
            import hashlib
            digest,name=row.split()
            assert hashlib.sha256((usb/name).read_bytes()).hexdigest()==digest
    doc=(usb/'UPDATE-0.6.0.md').read_text('utf8')
    blocks=re.findall(r'~~~sh\n(.*?)~~~',doc,re.S)
    state=root/'var/opt/SpeedCam'
    state.mkdir(parents=True)
    (state/'options').write_text('SC1 4')
    variables='\n'.join(blocks[0].splitlines()[:4])+'\n'
    def run(*idx):
        script='set -eu\nW=$PWD\nmount() { :; }\nsync() { :; }\n'
        commands=variables+''.join(blocks[i] for i in idx)
        commands=commands.replace('"$D/nbt-speedcamsd.new" --check', 'test -s')
        commands=re.sub(r'^\./nbt-speedcamsd.*? --check (\S+)$',r'test -s \1',commands,flags=re.M)
        commands=commands.replace('mkdir -p /opt/','mkdir -p $W/opt/').replace('cd /\n','cd "$W"\n')
        script+=re.sub('=/(mnt|var|opt)/',r'=$W/\1/',commands)
        subprocess.run([shell,'-s'],cwd=root,input=script.encode(),check=True,stdout=subprocess.DEVNULL)
    def snapshot():
        return {p.name:p.read_bytes() for p in active.iterdir()}
    (root/'opt/speedcam-backup').mkdir()
    (active/'nbt-speedcamsd').rename(state/'nbt-speedcamsd')
    (state/'cameras.txt').write_bytes(b'current database')
    run(1,2,3)
    assert snapshot()=={name:(usb/name).read_bytes() for name in names[:-1]}
    assert (state/'nbt-speedcamsd').read_bytes()==(usb/'nbt-speedcamsd').read_bytes()
    (state/'options').write_text('SC2 32')
    (state/'display').write_text('test options')
    run(4)
    assert (state/'display.060').read_text()=='test options'
    assert snapshot()=={name:old[name] for name in names[:-1]}
    assert (state/'nbt-speedcamsd').read_bytes()==old['nbt-speedcamsd']
    assert (state/'options').read_text()=='SC1 4'
    assert (state/'cameras.txt').read_bytes()==b'current database'
    print('0.6.0 update + rollback OK')
