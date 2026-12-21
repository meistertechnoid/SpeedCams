"""Run 0.6.4 update and rollback in a disposable tree, backing up the installed database and preserving settings."""
from pathlib import Path
import tempfile,subprocess,re,zipfile,hashlib,os
base=Path(__file__).resolve().parents[1]/'build'
shell='C:/Program Files/Git/bin/bash.exe' if os.name=='nt' else '/bin/sh'
with tempfile.TemporaryDirectory() as work:
    root=Path(work)
    usb=root/'mnt/umass00100t7'
    with zipfile.ZipFile(base/'SpeedCam-0.6.4-USB.zip') as archive:
        archive.extractall(usb)
    source=usb/'SpeedCam-0.6.4'
    import sys
    sys.path.insert(0,str(base.parent/'packaging'))
    from package import crc
    manual=(source/'UPDATE-0.6.4.md').read_text('utf8')
    for f in [*(source/'plugin').iterdir(),source/'cameras.txt',source/'nbt-speedcamsd']:
        assert f'{crc(f.read_bytes())} {f.stat().st_size} {f.name}' in manual
    for row in (source/'SHA256SUMS').read_text().splitlines():
        digest,name=row.split()
        assert hashlib.sha256((source/name).read_bytes()).hexdigest()==digest
    p=root/'opt/hmi/ID5/data/ro/Plugins/SpeedCam'
    d=root/'opt/speedcam'
    p.mkdir(parents=True)
    d.mkdir(parents=True)
    lib=p/'libSpeedCam.so'
    with zipfile.ZipFile(base/'SpeedCam-0.6.3-USB.zip') as archive:
        old=archive.read('SpeedCam-0.6.3/plugin/'+lib.name)
        old_daemon=archive.read('SpeedCam-0.6.3/nbt-speedcamsd')
        old_other=archive.read('SpeedCam-0.6.3/plugin/SpeedCam.xml')
        lib.write_bytes(old)
        (p/'SpeedCam.xml').write_bytes(old_other)
        (p/'SpeedCam.manifest').write_bytes(archive.read('SpeedCam-0.6.3/plugin/SpeedCam.manifest'))
        (p/'SpeedCam.pba').write_bytes(archive.read('SpeedCam-0.6.3/plugin/SpeedCam.pba'))
        (p/'SpeedCam_ALL_Images.zip').write_bytes(archive.read('SpeedCam-0.6.3/plugin/SpeedCam_ALL_Images.zip'))
        (p/'SpeedCam_ALL_Texts.zip').write_bytes(archive.read('SpeedCam-0.6.3/plugin/SpeedCam_ALL_Texts.zip'))
    (d/'nbt-speedcamsd').write_bytes(old_daemon)
    custom_db=b'1,30.0,55.0,1,60,0,0\n'
    (d/'cameras.txt').write_bytes(custom_db)
    prefs=root/'var/opt/SpeedCam'
    prefs.mkdir(parents=True)
    (prefs/'options').write_bytes(b'SC2 288\n')
    (prefs/'display').write_bytes(b'SCD2 1 0 0 0 0 0 1 1 0 0 0 2 0 0 0 0 0 ')
    blocks=re.findall(r'~~~sh\n(.*?)~~~',(source/'UPDATE-0.6.4.md').read_text('utf8'),re.S)
    def run(*idx):
        script='set -eu\nmount() { :; }\nsync() { :; }\n'
        commands='\n'.join(blocks[0].splitlines()[:4])+'\n'+''.join(blocks[i] for i in idx)
        commands=commands.replace('"$B/new/nbt-speedcamsd" --check','test -s')
        commands=re.sub(r'([= ])/(mnt|opt)/',r'\1$PWD/\2/',commands)
        subprocess.run([shell,'-s'],cwd=root,input=(script+commands).encode(),check=True,stdout=subprocess.DEVNULL)
    previous={f.name:f.read_bytes() for f in p.iterdir()}
    run(1,2)
    assert previous.keys()=={f.name for f in (source/'plugin').iterdir()}
    assert all((p/f).read_bytes()==(source/'plugin'/f).read_bytes() for f in previous)
    assert lib.read_bytes()==(source/'plugin'/lib.name).read_bytes()
    assert (d/'nbt-speedcamsd').read_bytes()==(source/'nbt-speedcamsd').read_bytes()
    assert (d/'cameras.txt').read_bytes()==(source/'cameras.txt').read_bytes()
    assert (prefs/'options').read_bytes()==b'SC2 288\n'
    assert (prefs/'display').read_bytes()==b'SCD2 1 0 0 0 0 0 1 1 0 0 0 2 0 0 0 0 0 '
    run(4)
    assert previous=={f.name:f.read_bytes() for f in p.iterdir()}
    assert lib.read_bytes()==old
    assert (d/'nbt-speedcamsd').read_bytes()==old_daemon
    assert (d/'cameras.txt').read_bytes()==custom_db
    assert (prefs/'options').read_bytes()==b'SC2 288\n'
    assert (prefs/'display').read_bytes()==b'SCD2 1 0 0 0 0 0 1 1 0 0 0 2 0 0 0 0 0 '
    print('0.6.4 update and rollback OK (plugin and database restored, settings preserved)')
