"""Run 0.6.2 update and rollback in a disposable tree, preserving database and settings."""
from pathlib import Path
import io
import tempfile,subprocess,re,zipfile,hashlib,os
base=Path(__file__).resolve().parents[1]/'build'
shell='C:/Program Files/Git/bin/bash.exe' if os.name=='nt' else '/bin/sh'
with tempfile.TemporaryDirectory() as work:
    root=Path(work)
    usb=root/'mnt/umass00100t7'
    with zipfile.ZipFile(base/'SpeedCam-0.6.2-USB.zip') as archive:
        archive.extractall(usb)
    source=usb/'SpeedCam-0.6.2'
    for row in (source/'SHA256SUMS').read_text().splitlines():
        digest,name=row.split()
        assert hashlib.sha256((source/name).read_bytes()).hexdigest()==digest
    p=root/'opt/hmi/ID5/data/ro/Plugins/SpeedCam'
    d=root/'opt/speedcam'
    p.mkdir(parents=True)
    d.mkdir(parents=True)
    lib=p/'libSpeedCam.so'
    with zipfile.ZipFile(base/'SpeedCam-0.6.1-USB.zip') as archive:
        old=archive.read('SpeedCam-0.6.1/plugin/'+lib.name)
        old_daemon=archive.read('SpeedCam-0.6.1/nbt-speedcamsd')
        old_other=archive.read('SpeedCam-0.6.1/plugin/SpeedCam.xml')
        lib.write_bytes(old)
        (p/'SpeedCam.xml').write_bytes(old_other)
        (p/'SpeedCam.manifest').write_bytes(archive.read('SpeedCam-0.6.1/plugin/SpeedCam.manifest'))
        (p/'SpeedCam.pba').write_bytes(archive.read('SpeedCam-0.6.1/plugin/SpeedCam.pba'))
        (p/'SpeedCam_ALL_Images.zip').write_bytes(archive.read('SpeedCam-0.6.1/plugin/SpeedCam_ALL_Images.zip'))
        (p/'SpeedCam_ALL_Texts.zip').write_bytes(archive.read('SpeedCam-0.6.1/plugin/SpeedCam_ALL_Texts.zip'))
    (d/'nbt-speedcamsd').write_bytes(old_daemon)
    custom_db=b'1,30.0,55.0,1,60,0,0\n'
    (d/'cameras.txt').write_bytes(custom_db)
    (d/'options').write_bytes(b'SC2 288\n')
    (d/'display').write_bytes(b'0 0 0 0 0 0 0 0 0 0 0 0 2 0 0 0 0 ')
    blocks=re.findall(r'~~~sh\n(.*?)~~~',(source/'UPDATE-0.6.2.md').read_text('utf8'),re.S)
    def run(*idx):
        script='set -eu\nmount() { :; }\nsync() { :; }\n'
        commands='\n'.join(blocks[0].splitlines()[:4])+'\n'+''.join(blocks[i] for i in idx)
        commands=commands.replace('"$B/new-daemon" --check','test -s')
        commands=re.sub(r'([= ])/(mnt|opt)/',r'\1$PWD/\2/',commands)
        subprocess.run([shell,'-s'],cwd=root,input=(script+commands).encode(),check=True,stdout=subprocess.DEVNULL)
    run(1,2)
    assert lib.read_bytes()==(source/'plugin'/lib.name).read_bytes()
    assert (d/'nbt-speedcamsd').read_bytes()==(source/'nbt-speedcamsd').read_bytes()
    assert (d/'cameras.txt').read_bytes()==custom_db
    assert (d/'options').read_bytes()==b'SC2 288\n'
    assert (d/'display').read_bytes()==b'0 0 0 0 0 0 0 0 0 0 0 0 2 0 0 0 0 '
    run(4)
    assert lib.read_bytes()==old
    assert (d/'nbt-speedcamsd').read_bytes()==old_daemon
    assert (d/'cameras.txt').read_bytes()==custom_db
    assert (d/'options').read_bytes()==b'SC2 288\n'
    assert (d/'display').read_bytes()==b'0 0 0 0 0 0 0 0 0 0 0 0 2 0 0 0 0 '
    print('0.6.2 update and rollback OK (database and settings preserved)')
