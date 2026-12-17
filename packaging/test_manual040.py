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
    with zipfile.ZipFile(base/'SpeedCam-0.3.0-USB.zip') as archive:
        old = {name:archive.read(name) for name in names}
        for name,data in old.items():
            (active/name).write_bytes(data)
    with zipfile.ZipFile(base/'SpeedCam-0.4.0-USB.zip') as archive:
        names.append('nbt-speedcamsd')
        archive.extractall(usb,members=names)
    doc = Path(__file__).with_name('MANUAL-0.4.0.md').read_text('utf8')
    blocks = re.findall(r'~~~sh\n(.*?)~~~',doc,re.S)
    def run(commands):
        script='set -eu\nW=$PWD\nmount() { :; }\nsync() { :; }\n'
        script+=commands.replace('/mnt/','$W/mnt/').replace('/opt/','$W/opt/').replace('cd /\n','cd "$W"\n')
        subprocess.run([shell,'-s'],cwd=root,input=script.encode(),check=True,stdout=subprocess.DEVNULL)
    def snapshot():
        return {p.name:p.read_bytes() for p in active.iterdir()}
    run(blocks[1].split('ls -la')[0]+''.join(blocks[2:8]))
    assert snapshot()=={name:(usb/name).read_bytes() for name in names}
    run(''.join(blocks[8:12])+blocks[7])
    assert snapshot()==old
    print('Manual update and byte-for-byte rollback verified')
