"""Cold boot of the F30 profile with only SpeedCam on a private shim."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[2]


def main():
    if not sys.flags.utf8_mode:
        sys.exit(subprocess.call([sys.executable, '-X', 'utf8', '-B', *sys.argv]))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--idemu', type=Path, default=ROOT.parent / 'IDEmu-windows-x64')
    args = parser.parse_args()
    emu = args.idemu.resolve()
    base = emu / 'environments/f30-bmw'
    sys.path.insert(0, str(emu))
    from idemu.runtime import Runtime, KEYS
    def hashes(folder):
        result = {}
        for name in ('boot.ifs', 'sda.img', 'sdb.img'):
            with (folder / name).open('rb') as f:
                result[name] = hashlib.file_digest(f, 'sha256').hexdigest()
        return result

    before = hashes(base / 'images')
    out = ROOT / 'build' / time.strftime('run-%Y%m%d-%H%M%S')
    out.mkdir()
    print(out, flush=True)
    env = json.loads((base / 'env.json').read_text(encoding='utf8'))
    env.update(id='speedcam'+str(os.getpid()), show_window=False, fast_boot=False)
    with tempfile.TemporaryDirectory(prefix='sc-f30-') as tmp:
        root = Path(tmp)
        subprocess.run([sys.executable, '-B', ROOT / 'tools/build/build.py', root], check=True)
        # The shim expects the daemon resources beside the plugin bundle, the same
        # way seventh.py/gps_scenario.py stage cameras.txt and bell.wav.
        shutil.copyfile(ROOT / 'assets/database/cameras.txt', root / 'cameras.txt')
        shutil.copyfile(ROOT / 'assets/sounds/bell.wav', root / 'bell.wav')
        images = root / 'images'
        images.mkdir()
        for name in ('boot.ifs', 'sda.img', 'sdb.img'):
            shutil.copyfile(base / 'images' / name, images / name)
        subprocess.run([sys.executable, '-B', ROOT / 'tools/emulator/make_shim.py',
                        emu, base / 'images/shim.img', root / 'SpeedCam',
                        images / 'shim.img'], check=True)
        rt = Runtime(str(root), env, str(root / 'runs'))

        def capture(name):
            frame = rt.screen_png()[0]
            if not frame:
                raise RuntimeError('No frame: ' + name)
            (out / (name + '.png')).write_bytes(frame)

        def press(name):
            rt.key(KEYS[name], 1)
            time.sleep(.12)
            rt.key(KEYS[name], 0)
            time.sleep(.95)

        try:
            existing = set(threading.enumerate())
            rt.start(cold=True)
            for i in range(150):
                time.sleep(1)
                if rt.state == 'running':
                    break
                if rt.state == 'error':
                    raise RuntimeError(rt.err)
            else:
                raise TimeoutError(rt.step)
            time.sleep(5)
            capture('initial')
            for i, key in enumerate('OPTION RIGHT PRESS RIGHT RIGHT RIGHT PRESS'.split()):
                press(key)
                capture(str(i))
            press('LEFT')
            capture('selection-a')
            time.sleep(51)
            capture('selection-b')
            press('RIGHT')
            press('PRESS')
            time.sleep(2)
            capture('selected')
            press('BACK')
            time.sleep(3)
            capture('home')
        finally:
            rt.stop()
            # On Windows the profiler holds boot-profile.csv until its last sample.
            for worker in set(threading.enumerate()) - existing:
                worker.join(timeout=2)
            if (root / 'logs').exists():
                shutil.copytree(root / 'logs', out / 'logs')
        log = (out / 'logs/renderer.log').read_text(encoding='utf8', errors='replace')
        log_lines = log.splitlines()
        starts = [i + 1 for i, line in enumerate(log_lines) if 'genericMain entered' in line]
        plugin = [i + 1 for i, line in enumerate(log_lines) if 'libSpeedCam.so' in line]
        first_plugin = plugin[0] if plugin else None
        hmi = {'starts': starts, 'plugin_load_line': first_plugin,
               'before_plugin': sum(1 for n in starts if first_plugin is not None and n < first_plugin),
               'after_plugin': sum(1 for n in starts if first_plugin is not None and n > first_plugin)}
        binding = re.search(r'model id 181 to (\d+)\.180', log)
        ids = [] if not binding else [int(x) for x in re.findall(
            r'appID=' + binding[1] + r' ID=181 line=0 cell=0 .*?TEXT_ID: (\d+)', log)]
        checks = {
            'stock_unchanged': before == hashes(images) == hashes(base / 'images'),
            'native_tile': log.count('padStateID(3801)') == 1,
            'hmi_stable': hmi['after_plugin'] == 0 and bool(starts),
            'registered': 'registering pad content by SpeedCam.180' in log,
            'wrap': (159, 100) in zip(ids, ids[1:]),
            'ticks': len(ids) >= 60 and all(100 <= a < 160 and b == 100 + (a - 99) % 60
                         for a, b in zip(ids, ids[1:])),
            'active': 'setting pad content to SpeedCam.180' in log,
            'visible': 'VISIBLE=1 event to 180' in log,
        }
        report = json.dumps(dict(checks=checks, text_ids=ids, stock=before, hmi=hmi), indent=2)
        (out / 'report.json').write_text(report, encoding='utf8')
        print(checks, len(ids), flush=True)
        if not all(checks.values()):
            sys.exit(1)


if __name__ == '__main__':
    main()