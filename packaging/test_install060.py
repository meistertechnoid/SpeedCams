"""Run the clean installation and rollback commands in a disposable tree."""
from pathlib import Path
import tempfile, subprocess, zipfile, re, os
base=Path(__file__).resolve().parents[1]/'build'
shell='C:/Program Files/Git/bin/bash.exe' if os.name=='nt' else '/bin/sh'
with tempfile.TemporaryDirectory() as work:
    root=Path(work)
    usb=root/'mnt/umass01200t7'
    active=root/'opt/hmi/ID5/data/ro/Plugins/SpeedCam'
    state=root/'var/opt/SpeedCam'
    active.parent.mkdir(parents=True)
    state.parent.mkdir(parents=True)
    with zipfile.ZipFile(base/'SpeedCam-0.6.0-USB.zip') as archive:
        archive.extractall(usb)
    blocks=re.findall(r'~~~sh\n(.*?)~~~',(usb/'MANUAL-0.6.0.md').read_text('utf8'),re.S)
    assert len(blocks)==6
    def run(*idx):
        commands='\n'.join(blocks[0].splitlines()[:4])+'\n'+''.join(blocks[i] for i in idx)
        commands=commands.replace('"$D/nbt-speedcamsd" --check', 'test -s')
        commands=commands.replace('cd /\n','cd "$W"\n')
        commands=re.sub(r'([= ])/(mnt|var|opt)/',r'\1$W/\2/',commands)
        script='set -eu\nW=$PWD\nmount() { :; }\nsync() { :; }\n'+commands
        subprocess.run([shell,'-s'],cwd=root,input=script.encode(),check=True,stdout=subprocess.DEVNULL)
    run(1,2,3)
    assert len(list(active.iterdir()))==6
    for p in active.iterdir(): assert p.read_bytes()==(usb/p.name).read_bytes()
    assert (state/'nbt-speedcamsd').read_bytes()==(usb/'nbt-speedcamsd').read_bytes()
    assert (state/'cameras.txt').read_bytes()==(usb/'database/cameras.txt').read_bytes()
    run(4,5)
    assert not active.exists() and not state.exists()
    assert (root/'var/opt/SpeedCam-060-disabled/cameras.txt').exists()
    assert (root/'opt/speedcam-backup/install-060/disabled/libSpeedCam.so').exists()
    print('0.6.0 clean install + rollback OK')
