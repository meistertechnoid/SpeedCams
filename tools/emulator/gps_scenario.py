"""End-to-end SpeedCam daemon scenario on IDEmu using the virtual car (no SC_ROUTE_TEST).

The bundle is the production SC_LIVE build. CarSim publishes real-layout MOST Status
frames (0x52/0 0x440, 0xCD/1 0xC00+0x203, 0x05/0 0x621/0x626/0x228) while the virtual GPS
moves north at 100 km/h toward a 40 km/h test camera 330 m ahead. Checks are taken from
the plugin/daemon log in the guest.
"""
import argparse
import math
import collections
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def hmi_diagnostics(log):
    """Locate HMI starts relative to the SpeedCam plugin load (IDEmu boot evidence)."""
    lines = log.splitlines()
    starts = [i + 1 for i, line in enumerate(lines) if 'genericMain entered' in line]
    plugin = [i + 1 for i, line in enumerate(lines) if 'libSpeedCam.so' in line]
    first = plugin[0] if plugin else None
    return {'starts': starts, 'plugin_load_line': first,
            'before_plugin': sum(1 for n in starts if first is not None and n < first),
            'after_plugin': sum(1 for n in starts if first is not None and n > first)}


CAM_LAT, CAM_LON = 55.0, 30.0
START_LAT = CAM_LAT - 330.0 / 111195.0
START_LON = CAM_LON


def main():
    if not sys.flags.utf8_mode:
        sys.exit(subprocess.call([sys.executable, '-X', 'utf8', '-B', *sys.argv]))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--idemu', type=Path, default=ROOT.parent / 'IDEmu-windows-x64')
    parser.add_argument('--show', action='store_true')
    parser.add_argument('--timeout', type=int, default=45, help='seconds to wait for match/passed')
    parser.add_argument('--bundle',type=Path,help='Exact production SpeedCam directory previously built by seventh.py')
    parser.add_argument('--database',type=Path,help='Run the synthetic eastbound approach to camera 590096')
    parser.add_argument('--sound',action='store_true',help='Enable over-speed sound in test options and expect a warning playback attempt')
    parser.add_argument('--fallback',action='store_true',help='Invalid 0x440 raw GPS while secondary navigation positions remain valid')
    args = parser.parse_args()
    target_id=590096 if args.database else 1
    match='match id=%d '%target_id
    passed_event='end id=%d reason=passed'%target_id
    emu = args.idemu.resolve()
    base = emu / 'environments/f30-bmw'
    sys.path.insert(0, str(emu))
    from idemu.runtime import Runtime
    from idemu.qnxfs.q6r import Q6
    from tile021 import tile_record
    sys.path.insert(0, str(ROOT / 'tools/build'))
    from build import build as build_bundle
    sys.path.insert(0, str(ROOT / 'tools/emulator'))
    from car_sim import CarSim, encode_440

    def hashes(folder):
        result = {}
        for name in ('boot.ifs', 'sda.img', 'sdb.img'):
            with (folder / name).open('rb') as f:
                result[name] = hashlib.file_digest(f, 'sha256').hexdigest()
        return result

    out = ROOT / 'build' / time.strftime('run-%Y%m%d-%H%M%S')
    out.mkdir(parents=True)
    print(out, flush=True)
    before = hashes(base / 'images')
    env = json.loads((base / 'env.json').read_text(encoding='utf8'))
    env.update(id='speedcam' + str(os.getpid()), show_window=args.show, fast_boot=False)
    with tempfile.TemporaryDirectory(prefix='sc-f30-') as tmp:
        root = Path(tmp)
        images = root / 'images'
        images.mkdir()
        for name in ('boot.ifs', 'sda.img', 'sdb.img'):
            shutil.copyfile(base / 'images' / name, images / name)
        (root / 'cameras.txt').write_text(
            '1,%.6f,%.6f,1,40,0,0\n' % (CAM_LON, CAM_LAT), encoding='ascii')
        if args.database:
            shutil.copyfile(args.database,root/'cameras.txt')
        shutil.copyfile(ROOT / 'assets/sounds/bell.wav', root / 'bell.wav')
        # Build the standalone PBA from the stock template on the temporary disk copy.
        q = Q6(str(images / 'sdb.img'))
        index = 1
        for part in b'ro/app/hmiconnecteddrive/hmicdrid6lpad.pba'.split(b'/'):
            index = next(i for i, name, _ in q.ls(index) if name == part)
        inode = q.inode(index)
        old = q.fdata(inode['size'], inode['_ptr'], inode['lv'])
        (out / 'SpeedCam.pba').write_bytes(tile_record(old, camera_demo=True))
        del q
        dst = root / 'SpeedCam'
        if args.bundle:
            shutil.copytree(args.bundle,dst)
        else:
            build_bundle(dst, emulator_title=True, camera_demo=True, layout=out / 'SpeedCam.pba',
                         gps='most')
        subprocess.run([sys.executable, '-B', ROOT / 'tools/emulator/make_shim.py',
                        emu, base / 'images/shim.img', dst, images / 'shim.img'], check=True)
        rt = Runtime(str(root), env, str(root / 'runs'))
        events = []
        report = {'checks': {}, 'events': events,
                  'bundle':{f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in dst.iterdir()}}

        def shell(cmd, wait=1.0):
            try:
                rt.mux.tail.clear()
                rt.mux.u.sendall((cmd + '\n').encode())
                time.sleep(wait)
                return ''.join(rt.mux.tail)
            except Exception as e:
                return 'SHELL_ERROR ' + repr(e)

        def guest_log():
            return shell('cat /dev/shmem/SpeedCam.log 2>/dev/null', 0.8)

        def parse_events(text):
            return re.findall(r'SC0[345]0 \d+ pid=\d+ [^\r\n]+', text)

        try:
            existing = set(__import__('threading').enumerate())
            rt.start(cold=True)
            for _ in range(180):
                time.sleep(1)
                if rt.state == 'running':
                    break
                if rt.state == 'error':
                    raise RuntimeError(rt.err)
            else:
                raise TimeoutError('IDEmu boot: ' + rt.step)
            time.sleep(4)
            # The serial mux stores chunks in a bounded deque; keep the whole log while polling.
            rt.mux.tail = collections.deque(maxlen=65536)
            # Wait until the plugin initialised (it requests the daemon from its 1 s tick).
            loaded = False
            for _ in range(35):
                log = guest_log()
                if 'ready controller=3801' in log or 'init result=1' in log:
                    loaded = True
                    break
                time.sleep(1)
            if not loaded:
                report['boot_log'] = guest_log()[-4000:]
                raise RuntimeError('SpeedCam plugin did not start')
            if args.database or args.sound:
                options = 5412 if args.sound else 292   # sound on, 75 % volume = 5412
                shell('echo SC2 %d > /dev/shmem/SpeedCam.options' % options)
            shell('P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam; D=/opt/speedcam; '
                  'mkdir -p $D; cp $P/cameras.txt $D/; cp $P/bell.wav $D/; cp $P/nbt-speedcamsd $D/; '
                  'chmod 755 $D/nbt-speedcamsd; chmod 644 $D/bell.wav; ls -l $D')
            # Wait for the plugin to spawn the daemon (retry interval up to 15 s).
            started = False
            for _ in range(30):
                log = guest_log()
                if 'daemon started' in log:
                    started = True
                    break
                time.sleep(1)
            if not started:
                report['boot_log'] = guest_log()[-4000:]
                raise RuntimeError('daemon did not start')
            # Move north at 100 km/h toward the 40 km/h camera.
            lat,lon,heading=START_LAT,START_LON,0.0
            if args.database:
                # The logged geometry is known, the actual vehicle trace is private.
                lat=56.84429-36.3/111195.0
                lon=35.79361-996/(111195.0*math.cos(math.radians(56.84429)))
                heading=90.0
            rt.gps.set(lat=lat, lon=lon, alt=100.0, fix=True, sats=12, hdop=0.8)
            rt.gps.set_mode('manual', heading=heading, speed_kmh=100.0)
            devs = re.findall(r'deviceId=0x([0-9A-Fa-f]+)', guest_log())
            target = int(devs[-1], 16) if devs else None
            sim = CarSim(rt, gear=4, condition=1, interval=0.5, target_device=target,
                         primary_valid=False if args.fallback else None)
            sim.start()
            try:
                passed = False
                end = time.time() + args.timeout
                while time.time() < end:
                    time.sleep(1)
                    log = guest_log()
                    if passed_event in log and match in log:
                        passed = True
                        break
                log = guest_log()
            finally:
                sim.stop()
            events = parse_events(log)
            report['events'] = events
            text = '\n'.join(events)
            (out / 'events.txt').write_text(text, encoding='utf8')
            (out / 'SpeedCam.log').write_text(log, encoding='utf8')
            accepted = [int(x) for x in re.findall(r'accepted=(\d+)', text)]
            c00 = [int(x) for x in re.findall(r'C00=(\d+)', text)]
            h203 = [int(x) for x in re.findall(r'203=(\d+)', text)]
            published = {'%02X/%d/%03X' % key: count for key, count in sim.counts.items()}
            # IDEmu's HMI does not subscribe to 0xCD/1 C00/203 (it uses 0xCD/3), so the
            # guest MOST router does not forward those frames to the daemon; the helper
            # still publishes them on the bridge (checked by published_c00/published_203).
            checks = {
                'stock_unchanged': before == hashes(images) == hashes(base / 'images'),
                'daemon_started': 'daemon started' in text,
                'gps_valid': max(accepted or [0]) > 0,
                'match': match in text,
                'overspeed': 'overspeed=1' in text,
                'passed': passed_event in text,
                'published_440': sim.counts.get((0x52, 0, 0x440), 0) > 0,
                'published_c00': sim.counts.get((0xCD, 1, 0xC00), 0) > 0,
                'published_203': sim.counts.get((0xCD, 1, 0x203), 0) > 0,
                'published_621': sim.counts.get((0x05, 0, 0x621), 0) > 0,
                'safety_subscribed': 'safety subscribed' in text,
                'single_hmi': True,
            }
            if args.fallback:
                checks['nav_fallback'] = bool(
                    'GPS nav fallback src=' in text and 'mode=nav' in text and
                    re.search(r'nav=\d+/\d+/\d+ used=[1-3]', text) and
                    re.search(r'navRej=none', text))
            renderer_log = (root / 'logs' / 'renderer.log').read_text(encoding='utf8', errors='replace')
            hmi = hmi_diagnostics(renderer_log)
            report['hmi'] = hmi
            checks['single_hmi'] = hmi['after_plugin'] == 0 and bool(hmi['starts'])
            if args.database:
                checks['database']='DB count=208190 error=0' in text
                report['database_sha256']=hashlib.sha256(args.database.read_bytes()).hexdigest()
            if args.sound:
                checks['sound_warning']=bool(re.search(r'SOUND warning stamp=\d+ start wav=/opt/speedcam/bell\.wav', text) and
                                             re.search(r'SOUND warning result=(ok|unavailable|failed)', text))
            report['checks'] = checks
            report['accepted'] = max(accepted or [0])
            report['daemon_c00'] = max(c00 or [0])
            report['daemon_heading203'] = max(h203 or [0])
            report['published'] = published
            report['passed'] = passed
        finally:
            try:
                rt.stop()
            except Exception:
                pass
            for worker in set(__import__('threading').enumerate()) - existing:
                worker.join(timeout=2)
            if (root / 'logs').exists():
                shutil.copytree(root / 'logs', out / 'logs', dirs_exist_ok=True)
        (out / 'report.json').write_text(json.dumps(report, indent=2), encoding='utf8')
        print(report['checks'], flush=True)
        if not all(report['checks'].values()):
            sys.exit(1)


if __name__ == '__main__':
    main()
