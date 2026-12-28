"""Run 0.7.15 update and rollback with the installer script and manual instructions."""
from pathlib import Path
import tempfile, subprocess, re, zipfile, hashlib, os, sys

base = Path(__file__).resolve().parents[1] / 'build'
shell = 'C:/Program Files/Git/bin/bash.exe' if os.name == 'nt' else '/bin/sh'
sys.path.insert(0, str(base.parent / 'packaging'))
from package import crc

with zipfile.ZipFile(base / 'SpeedCam-0.7.15-USB.zip') as archive:
    names = set(archive.namelist())
    assert 'SpeedCam-0.7.15/speedcam-install.sh' in names
    payload = archive.read('SpeedCam-0.7.15/speedcam-install.sh')
    assert b'@CHECKS' not in payload and b'@VERSION' not in payload

with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    usb = root / 'usb'
    with zipfile.ZipFile(base / 'SpeedCam-0.7.15-USB.zip') as archive:
        archive.extractall(usb)
    source = usb / 'SpeedCam-0.7.15'

    manual = (source / 'UPDATE-0.7.15.md').read_text('utf8')
    assert 'DB count=208190 error=0 source=1' in manual
    assert 'loaded=208190' in manual
    assert 'speedcam-install.sh' in manual
    assert '0.7.15' in manual and '0x53430707' in manual
    assert 'семь новых' in manual and 'Вернуть встроенную базу' in manual
    assert 'HUD probe' in manual
    checked = [*(source / 'plugin').iterdir(), source / 'cameras.txt', source / 'nbt-speedcamsd',
               source / 'bell.wav', source / 'speedcam-install.sh']
    for f in checked:
        assert f'{crc(f.read_bytes())} {f.stat().st_size} {f.name}' in manual, f.name
    for row in (source / 'SHA256SUMS').read_text().splitlines():
        digest, name = row.split()
        assert hashlib.sha256((source / name).read_bytes()).hexdigest() == digest, name

    def setup_tree(where, bell=False):
        p = where / 'opt/hmi/ID5/data/ro/Plugins/SpeedCam'
        d = where / 'opt/speedcam'
        p.mkdir(parents=True)
        d.mkdir(parents=True)
        with zipfile.ZipFile(base / 'SpeedCam-0.7.14-USB.zip') as archive:
            old_prefix = 'SpeedCam-0.7.14/plugin/'
            for name in (n for n in archive.namelist() if n.startswith(old_prefix)):
                (p / name[len(old_prefix):]).write_bytes(archive.read(name))
            old_daemon = archive.read('SpeedCam-0.7.14/nbt-speedcamsd')
        old_plugin = {f.name: f.read_bytes() for f in p.iterdir()}
        (d / 'nbt-speedcamsd').write_bytes(old_daemon)
        custom_db = b'1,30.0,55.0,1,60,0,0\n'
        (d / 'cameras.txt').write_bytes(custom_db)
        custom_bell = None
        if bell:
            custom_bell = b'RIFF-old-bell'
            (d / 'bell.wav').write_bytes(custom_bell)
        prefs = where / 'var/opt/SpeedCam'
        prefs.mkdir(parents=True)
        (prefs / 'options').write_bytes(b'SC2 288\n')
        display = b'SCD2 1 0 0 0 0 0 1 1 0 0 0 2 0 0 0 0 0 '
        (prefs / 'display').write_bytes(display)
        return p, d, prefs, old_plugin, old_daemon, custom_db, custom_bell, display

    # The installer script: check, install, rollback (with and without an old bell.wav).
    for bell in (False, True):
        base_name = 'script-root-bell' if bell else 'script-root'
        p, d, prefs, old_plugin, old_daemon, custom_db, custom_bell, display = setup_tree(root / base_name, bell)
        testroot = (root / base_name).as_posix()
        env = dict(os.environ, SPEEDCAM_TESTROOT=testroot)
        script = source / 'speedcam-install.sh'

        def run_script(action, check=True):
            return subprocess.run([shell, str(script), action],
                                  env=env, capture_output=True, text=True, check=check)

        r = run_script('check')
        assert 'OK:' in r.stdout, r.stdout + r.stderr
        assert not (root / base_name / 'opt/speedcam-backup').exists()
        assert run_script('bogus', check=False).returncode != 0
        r = run_script('install')
        assert 'OK: SpeedCam 0.7.15 installed' in r.stdout, r.stdout + r.stderr
        assert all((p / f).read_bytes() == (source / 'plugin' / f).read_bytes() for f in old_plugin)
        assert (d / 'nbt-speedcamsd').read_bytes() == (source / 'nbt-speedcamsd').read_bytes()
        assert (d / 'cameras.txt').read_bytes() == (source / 'cameras.txt').read_bytes()
        assert (d / 'bell.wav').read_bytes() == (source / 'bell.wav').read_bytes()
        assert (prefs / 'options').read_bytes() == b'SC2 288\n'
        assert (prefs / 'display').read_bytes() == display
        backup = root / base_name / 'opt/speedcam-backup/upgrade-0715'
        if bell:
            assert (backup / 'previous/bell.wav').read_bytes() == custom_bell
        else:
            assert (backup / 'previous/bell.wav.absent').exists()
        assert (backup / 'previous/cameras.txt').read_bytes() == custom_db
        # A second install must refuse an existing backup directory.
        assert run_script('install', check=False).returncode != 0
        r = run_script('rollback')
        assert 'OK: SpeedCam rolled back' in r.stdout, r.stdout + r.stderr
        assert old_plugin == {f.name: f.read_bytes() for f in p.iterdir()}
        assert (d / 'nbt-speedcamsd').read_bytes() == old_daemon
        assert (d / 'cameras.txt').read_bytes() == custom_db
        if bell:
            assert (d / 'bell.wav').read_bytes() == custom_bell
        else:
            assert not (d / 'bell.wav').exists()
        assert (prefs / 'options').read_bytes() == b'SC2 288\n'
        assert (prefs / 'display').read_bytes() == display

    # Manual instructions: backup/stage, install with post-checks, and rollback.
    root_manual = root / 'manual-root'
    p, d, prefs, old_plugin, old_daemon, custom_db, custom_bell, display = setup_tree(root_manual)
    usb_manual = root_manual / 'mnt/umass00100t7'
    with zipfile.ZipFile(base / 'SpeedCam-0.7.15-USB.zip') as archive:
        archive.extractall(usb_manual)
    blocks = re.findall(r'~~~sh\n(.*?)~~~', manual, re.S)
    assert len(blocks) == 7, len(blocks)
    backup_block = next(b for b in blocks if 'set -eu' in b and 'mkdir "$B"' in b)
    install_block = next(b for b in blocks if 'mv -f "$B/new/cameras.txt"' in b)
    rollback_block = next(b for b in blocks if 'set -eu' in b and 'restore-bell.wav' in b)

    def run_manual(*selected):
        script = 'mount() { :; }\nsync() { :; }\n'
        commands = '\n'.join(blocks[0].splitlines()[:4]) + '\n' + ''.join(selected)
        commands = re.sub(r'"[^"]*nbt-speedcamsd" --check ("[^"]*cameras\.txt")', r'test -s \1', commands)
        commands = re.sub(r'([= ])/(mnt|opt)/', r'\1$PWD/\2/', commands)
        subprocess.run([shell, '-s'], cwd=root_manual, input=(script + commands).encode(),
                       check=True, stdout=subprocess.DEVNULL)

    run_manual(backup_block, install_block)
    assert all((p / f).read_bytes() == (source / 'plugin' / f).read_bytes() for f in old_plugin)
    assert (d / 'nbt-speedcamsd').read_bytes() == (source / 'nbt-speedcamsd').read_bytes()
    assert (d / 'cameras.txt').read_bytes() == (source / 'cameras.txt').read_bytes()
    assert (d / 'bell.wav').read_bytes() == (source / 'bell.wav').read_bytes()
    assert (prefs / 'options').read_bytes() == b'SC2 288\n'
    run_manual(rollback_block)
    assert old_plugin == {f.name: f.read_bytes() for f in p.iterdir()}
    assert (d / 'nbt-speedcamsd').read_bytes() == old_daemon
    assert (d / 'cameras.txt').read_bytes() == custom_db
    assert not (d / 'bell.wav').exists()
    assert (prefs / 'options').read_bytes() == b'SC2 288\n'

    print('0.7.15 install script and manual update/rollback OK (plugin, database, bell.wav; settings preserved)')
