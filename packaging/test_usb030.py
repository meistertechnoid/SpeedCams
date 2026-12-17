"""Run the packaged POSIX script in a private mock tree. Never calls mount or SSH."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import hashlib
import zipfile

dist = Path(__file__).resolve().parents[1] / 'build'
shell = 'C:/Program Files/Git/bin/bash.exe' if os.name == 'nt' else '/bin/sh'
def mock_system(script):
    script = script.replace('/opt/', './opt/').replace('/tmp/', './tmp/').replace('/fs/sda0', './fs/sda0')
    script = script.replace('set -eu', '''set -eu
uname() { if [ "$1" = -s ]; then echo QNX; else echo armle; fi; }
id() { echo 0; }
mount() { echo "$1" >> mounts; }
sync() { :; }
mv() {
        if [ -f inject ] && [ "$1" = "$backup/new" ]; then return 42; fi
        command mv "$@"
}''')
    return script

with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    (root/'tmp').mkdir()
    hmi = root/'opt/hmi/ID5'
    parent = hmi/'data/ro/Plugins'
    target = parent/'SpeedCam'
    parent.parent.mkdir(parents=True)
    for path in ('bin/HmiMain3D', 'lib/libAppFramework.A.so', 'lib/libCoreFramework.A.so'):
        (hmi/path).parent.mkdir(exist_ok=True)
        (hmi/path).write_bytes(b'fixture')
    usb = root/'mnt/umass01200t12'
    with zipfile.ZipFile(dist/'SpeedCam-0.3.0-USB.zip') as archive:
        assert all('/' not in name and '\\' not in name for name in archive.namelist())
        archive.extractall(usb)
    for line in (usb/'SHA256SUMS').read_text('ascii').splitlines():
        digest, name = line.split('  ')
        assert hashlib.sha256((usb/name).read_bytes()).hexdigest() == digest
    installer = usb/'speedcam.sh'
    installer.write_bytes(mock_system(installer.read_text('utf8')).encode())

    def usb_run(action, expected=True):
        result = subprocess.run([shell, installer.relative_to(root).as_posix(), action],
                                cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if (result.returncode == 0) != expected:
            raise RuntimeError((action, result.stdout))
        print('USB', action, 'OK' if expected else 'blocked as expected')

    usb_run('check')
    assert not parent.exists()
    xml = usb/'SpeedCam.xml'
    data = xml.read_bytes()
    xml.write_bytes(b'bad')
    usb_run('check', False)
    usb_run('install', False)
    assert not (root/'mounts').exists()
    xml.write_bytes(data)
    usb_run('install')
    usb_run('verify')
    usb_run('rollback')
    assert not target.exists()
    other = parent/'NbtAad/NbtAad.manifest'
    other.parent.mkdir()
    other.write_text('<id>210</id>')
    target.mkdir()
    with zipfile.ZipFile(dist/'SpeedCam-0.2.3-USB.zip') as archive:
        old = {name:archive.read(name) for name in archive.namelist()
               if name.startswith(('libSpeedCam.', 'SpeedCam.','SpeedCam_'))}
    assert len(old)==6
    for name,b in old.items():
        (target/name).write_bytes(b)
    def snapshot():
        return {f.name:f.read_bytes() for f in target.iterdir()}
    (target/'unknown').touch()
    usb_run('install', False)
    (target/'unknown').unlink()
    (root/'inject').touch()
    usb_run('install', False)
    assert snapshot()==old
    (root/'inject').unlink()
    for managed in (False,True):
        if managed:
            (target/'.speedcam-release').write_text('1234')
        initial=snapshot()
        usb_run('install')
        usb_run('verify')
        latest=snapshot()
        assert len(latest)==7
        for f,b in latest.items():
            if not f.startswith('.'):
                assert b==(usb/f).read_bytes()
        usb_run('rollback')
        assert snapshot()==initial
    usb_run('install')
    usb_run('uninstall')
    assert not target.exists() and other.read_text()=='<id>210</id>'
    assert (root/'mounts').read_text().splitlines()==['-uw','-ur']*9
    assert not (root/'tmp/speedcam-install.lock').exists()
    print('USB 0.3.0 OK')
