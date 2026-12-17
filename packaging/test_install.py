"""Run the packaged POSIX script in a private mock tree. Never calls mount or SSH."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from package import crc

dist = Path(__file__).resolve().parents[1] / 'build/SpeedCam-0.1.1-SSH'
shell = 'C:/Program Files/Git/bin/bash.exe' if os.name == 'nt' else '/bin/sh'
script = (dist / 'manage.sh').read_text('utf8')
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
    for path, signature in [('bin/HmiMain3D','1915840617 59792948'),
                            ('lib/libAppFramework.A.so','4029060394 51524'),
                            ('lib/libCoreFramework.A.so','112813234 95312')]:
        script = script.replace(signature, f'{crc(b"fixture")} 7')


    return script


script = mock_system(script)


def run(action, token, want=True):
    p = subprocess.run([shell, '-s', action, token], cwd=root, input=script.encode(),
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if (p.returncode == 0) != want:
        raise RuntimeError((action, token, p.returncode, p.stdout))
    print(action, token, 'ok' if want else 'blocked as expected')


with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    (root/'tmp').mkdir()
    hmi = root/'opt/hmi/ID5'
    parent = hmi/'data/ro/Plugins'
    target = parent/'SpeedCam'
    other = parent/'NbtAad/NbtAad.manifest'
    other.parent.mkdir(parents=True)
    other.write_text('<id>210</id>')
    for path in ('bin/HmiMain3D', 'lib/libAppFramework.A.so', 'lib/libCoreFramework.A.so'):
        (hmi/path).parent.mkdir(exist_ok=True)
        (hmi/path).write_bytes(b'fixture')
    for tok in 'abcd':
        shutil.copytree(dist/'SpeedCam', root/('tmp/speedcam-' + tok))
    run('check','a')
    (hmi/path).write_bytes(b'bad')
    run('install','a',False)
    (hmi/path).write_bytes(b'fixture')
    other.write_text('<id> 211 </id>')
    run('install','a',False)
    other.write_text('<id>210</id>')
    (root/'tmp/speedcam-d/SpeedCam.xml').write_bytes(b'bad')
    run('install','d',False)
    assert not (root/'mounts').exists()
    run('install','a')
    (root/'inject').touch()
    run('install','b',False)
    assert (target/'.speedcam-release').read_text().strip() == 'a'
    (root/'inject').unlink()
    run('install','c')
    run('rollback','a',False)
    run('rollback','c')
    run('rollback','a')
    assert not target.exists()
    shutil.copytree(dist/'SpeedCam', root/'tmp/speedcam-e')
    run('install','e')
    run('uninstall','f')
    assert not target.exists() and other.read_text() == '<id>210</id>'
    assert (root/'mounts').read_text().splitlines() == ['-uw','-ur'] * 7
    assert not (root/'tmp/speedcam-install.lock').exists()
    print('OK')

# Check the actual distribution's command line without opening a network connection.
import importlib.util
from unittest.mock import patch
spec = importlib.util.spec_from_file_location('release', dist/'deploy.py')
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)
with patch('sys.argv', ['deploy.py', 'install', '127.0.0.1', '--port', '6969']), \
        patch.object(release.subprocess, 'run') as command:
    release.main()
    calls = command.call_args_list
    assert len(calls) == 4
    assert calls[0].args[0][-1].startswith('sh -s check ')
    assert calls[1].args[0][-1].startswith('umask 077 && mkdir /tmp/speedcam-')
    assert calls[2].args[0][:4] == ['scp','-O','-P','6969']
    assert calls[3].args[0][-1].startswith('sh -s install ')
    assert calls[3].kwargs['input'] == (dist/'manage.sh').read_bytes()
print('CLI OK (mock SSH/SCP)')

# Exercise the flat USB archive as extracted, from a different working directory.
import zipfile
import hashlib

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
    with zipfile.ZipFile(dist.parent/'SpeedCam-0.1.1-USB.zip') as archive:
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
    for f in release.FILES:
        assert (target/f).read_bytes() == (usb/f).read_bytes()
    marker = target/'.speedcam-release'
    first = marker.read_bytes()
    usb_run('install')
    assert marker.read_bytes() != first
    usb_run('rollback')
    assert marker.read_bytes() == first
    usb_run('rollback')
    assert not target.exists()
    usb_run('install')
    usb_run('uninstall')
    assert not target.exists()
    assert (root/'mounts').read_text().splitlines() == ['-uw','-ur'] * 6
    print('USB archive OK')
