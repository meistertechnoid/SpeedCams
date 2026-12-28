"""Run 0.7.12 update and rollback in a disposable tree, backing up the installed database and preserving settings."""
from pathlib import Path
import tempfile, subprocess, re, zipfile, hashlib, os

base = Path(__file__).resolve().parents[1] / 'build'
shell = 'C:/Program Files/Git/bin/bash.exe' if os.name == 'nt' else '/bin/sh'

with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    usb = root / 'mnt/umass00100t7'
    with zipfile.ZipFile(base / 'SpeedCam-0.7.12-USB.zip') as archive:
        archive.extractall(usb)
    source = usb / 'SpeedCam-0.7.12'

    import sys
    sys.path.insert(0, str(base.parent / 'packaging'))
    from package import crc

    manual = (source / 'UPDATE-0.7.12.md').read_text('utf8')
    assert 'DB count=208190 error=0' in manual
    assert 'семь новых' in manual and '55044' in manual
    assert '0.7.12' in manual and 'широкий шаблон RHMI' in manual
    checked = [*(source / 'plugin').iterdir(), source / 'cameras.txt', source / 'nbt-speedcamsd', source / 'bell.wav']
    for f in checked:
        assert f'{crc(f.read_bytes())} {f.stat().st_size} {f.name}' in manual, f.name
    for row in (source / 'SHA256SUMS').read_text().splitlines():
        digest, name = row.split()
        assert hashlib.sha256((source / name).read_bytes()).hexdigest() == digest, name

    p = root / 'opt/hmi/ID5/data/ro/Plugins/SpeedCam'
    d = root / 'opt/speedcam'
    p.mkdir(parents=True)
    d.mkdir(parents=True)
    lib = p / 'libSpeedCam.so'

    with zipfile.ZipFile(base / 'SpeedCam-0.7.11-USB.zip') as archive:
        old_names = archive.namelist()
        old_prefix = 'SpeedCam-0.7.11/plugin/'
        for name in [n for n in old_names if n.startswith(old_prefix)]:
            short = name[len(old_prefix):]
            (p / short).write_bytes(archive.read(name))
        old_daemon = archive.read('SpeedCam-0.7.11/nbt-speedcamsd')
        (d / 'nbt-speedcamsd').write_bytes(old_daemon)

    custom_db = b'1,30.0,55.0,1,60,0,0\n'
    (d / 'cameras.txt').write_bytes(custom_db)
    prefs = root / 'var/opt/SpeedCam'
    prefs.mkdir(parents=True)
    (prefs / 'options').write_bytes(b'SC2 288\n')
    display = b'SCD2 1 0 0 0 0 0 1 1 0 0 0 2 0 0 0 0 0 '
    (prefs / 'display').write_bytes(display)

    blocks = re.findall(r'~~~sh\n(.*?)~~~', manual, re.S)
    assert len(blocks) == 5, len(blocks)

    def run(*idx):
        script = 'mount() { :; }\nsync() { :; }\n'
        commands = '\n'.join(blocks[0].splitlines()[:4]) + '\n' + ''.join(blocks[i] for i in idx)
        commands = commands.replace('"$B/new/nbt-speedcamsd" --check', 'test -s')
        commands = re.sub(r'([= ])/(mnt|opt)/', r'\1$PWD/\2/', commands)
        subprocess.run([shell, '-s'], cwd=root, input=(script + commands).encode(), check=True, stdout=subprocess.DEVNULL)

    previous = {f.name: f.read_bytes() for f in p.iterdir()}
    run(1, 2)
    assert previous.keys() == {f.name for f in (source / 'plugin').iterdir()}
    assert all((p / f).read_bytes() == (source / 'plugin' / f).read_bytes() for f in previous)
    assert lib.read_bytes() == (source / 'plugin' / lib.name).read_bytes()
    assert (d / 'nbt-speedcamsd').read_bytes() == (source / 'nbt-speedcamsd').read_bytes()
    assert (d / 'cameras.txt').read_bytes() == (source / 'cameras.txt').read_bytes()
    assert (d / 'bell.wav').read_bytes() == (source / 'bell.wav').read_bytes()
    assert (prefs / 'options').read_bytes() == b'SC2 288\n'
    assert (prefs / 'display').read_bytes() == display

    run(4)
    assert previous == {f.name: f.read_bytes() for f in p.iterdir()}
    assert lib.read_bytes() == previous['libSpeedCam.so']
    assert (d / 'nbt-speedcamsd').read_bytes() == old_daemon
    assert (d / 'cameras.txt').read_bytes() == custom_db
    assert not (d / 'bell.wav').exists()
    assert (prefs / 'options').read_bytes() == b'SC2 288\n'
    assert (prefs / 'display').read_bytes() == display

    # A pre-existing bell.wav is backed up and restored too; start with a fresh backup dir.
    import shutil
    shutil.rmtree(root / 'opt/speedcam-backup/upgrade-0712')
    custom_bell = b'RIFF-old-bell'
    (d / 'bell.wav').write_bytes(custom_bell)
    run(1, 2)
    assert (d / 'bell.wav').read_bytes() == (source / 'bell.wav').read_bytes()
    run(4)
    assert (d / 'bell.wav').read_bytes() == custom_bell
    assert (d / 'nbt-speedcamsd').read_bytes() == old_daemon
    assert (d / 'cameras.txt').read_bytes() == custom_db

    print('0.7.12 update and rollback OK (plugin, database, bell.wav restored; settings preserved)')
