"""Test the dynamically registered native ID6L tile on temporary F30 007_051_002 disks."""
from contextlib import contextmanager
import hashlib
import argparse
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


def hmi_diagnostics(log):
    """Locate HMI starts relative to the SpeedCam plugin load (IDEmu boot evidence)."""
    lines = log.splitlines()
    starts = [i + 1 for i, line in enumerate(lines) if 'genericMain entered' in line]
    plugin = [i + 1 for i, line in enumerate(lines) if 'libSpeedCam.so' in line]
    first = plugin[0] if plugin else None
    return {'starts': starts, 'plugin_load_line': first,
            'before_plugin': sum(1 for n in starts if first is not None and n < first),
            'after_plugin': sum(1 for n in starts if first is not None and n > first)}


def main():
    if not sys.flags.utf8_mode:
        sys.exit(subprocess.call([sys.executable, '-X', 'utf8', '-B', *sys.argv]))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--idemu', type=Path, default=ROOT.parent / 'IDEmu-windows-x64')
    parser.add_argument('--show', action='store_true')
    parser.add_argument('--seconds', type=int, default=65)
    parser.add_argument('--resource-only', action='store_true', help='Generate the standalone test layout without starting IDEmu')
    parser.add_argument('--cameras', action='store_true', help='Camera demo, move and cold restart')
    parser.add_argument('--render-test', action='store_true', help='Short render and lifecycle checks with the camera demo')
    parser.add_argument('--control', action='store_true', help='Media and carousel without any test plugin')
    parser.add_argument('--fallback-test', action='store_true', help='Omit the standalone PBA from the camera bundle')
    parser.add_argument('--guest-mismatch', action='store_true', help='QNX test with an unavailable registry service')
    parser.add_argument('--auto-test', action='store_true', help='Cold boot the standalone camera bundle without test instrumentation')
    parser.add_argument('--replay', type=Path, help='Reuse all six SpeedCam files from a previous --auto-test run')
    parser.add_argument('--recovery-test',action='store_true',help='Simulate delayed readiness, saved slot, gap and missing slot')
    parser.add_argument('--menu-test',action='store_true')
    parser.add_argument('--database',type=Path,default=ROOT/'assets/database/cameras.txt')
    parser.add_argument('--gps',choices=['route','most'])
    args = parser.parse_args()
    if args.menu_test or args.gps: args.auto_test=True
    if args.recovery_test:
        if args.replay: parser.error('Recovery simulation requires a dedicated build')
        args.auto_test=True
    if args.replay:
        args.auto_test = True
    if args.auto_test and (args.control or args.resource_only or args.render_test or args.guest_mismatch or args.fallback_test):
        parser.error('Use --auto-test alone')
    args.cameras = args.cameras or args.auto_test
    if args.guest_mismatch and (args.fallback_test or args.control or args.resource_only or args.cameras or args.render_test):
        parser.error('Use --guest-mismatch alone')
    if args.fallback_test and (args.control or args.resource_only or args.cameras or args.render_test):
        parser.error('Use --fallback-test alone')
    sys.path.insert(0, str(ROOT / 'tools/build'))
    if args.control and (args.render_test or args.cameras or args.resource_only):
        parser.error('Use --control alone')
    args.cameras = args.cameras or args.render_test or args.fallback_test
    if args.seconds < 10 or not __debug__:
        parser.error('Use at least 10 seconds and run without -O')
    emu = args.idemu.resolve()
    base = emu / 'environments/f30-bmw'
    sys.path.insert(0, str(emu))
    from idemu.runtime import Runtime, KEYS
    from tile021 import tile_record
    from drive import resolve_focus, exercise

    out = ROOT / 'build' / time.strftime('run-%Y%m%d-%H%M%S')
    out.mkdir(parents=True)
    print(out, flush=True)
    env = json.loads((base / 'env.json').read_text(encoding='utf8'))
    env.update(id='speedcam'+str(os.getpid()), show_window=args.show, fast_boot=False)
    with tempfile.TemporaryDirectory(prefix='sc-f30-') as tmp:
        root = Path(tmp)
        images = root / 'images'
        images.mkdir()
        for name in (('sdb.img',) if args.resource_only else ('boot.ifs', 'sda.img', 'sdb.img')):
            shutil.copyfile(base / 'images' / name, images / name)
        from idemu.qnxfs.qnx4 import R
        from idemu.qnxfs.q6r import Q6

        def fingerprint(folder):
            hashes = {}
            for name in ('sda.img', 'sdb.img', 'boot.ifs'):
                with (folder / name).open('rb') as stream:
                    hashes[name] = hashlib.file_digest(stream, "sha256").hexdigest()
            reader = R(str(folder / 'sda.img'))
            try:
                entry = dict(reader.walk())['/repository/istep/opt/hmi/ID5/bin/HmiMain3D']
                hashes['HmiMain3D'] = hashlib.sha256(reader.read(entry)).hexdigest()
            finally:
                reader.f.close()
            return hashes
        db = images / 'sdb.img'
        if not args.resource_only:
            before = fingerprint(base / 'images')
        if not args.control and not args.replay:
            q = Q6(str(db))
            index = 1
            for part in b'ro/app/hmiconnecteddrive/hmicdrid6lpad.pba'.split(b'/'):
                index = next(i for i, name, _ in q.ls(index) if name == part)
            inode = q.inode(index)
            old = q.fdata(inode['size'], inode['_ptr'], inode['lv'])
            # The factory receives a separate PBA in the plugin directory.
            (out / 'SpeedCam.pba').write_bytes(tile_record(old, camera_demo=args.cameras))
            del q
            if args.resource_only:
                print('Generated standalone SpeedCam.pba for research only')
                return
        dst = root / 'SpeedCam'
        if args.replay:
            previous = json.loads((args.replay / 'report.json').read_text(encoding='utf8'))
            files = {'SpeedCam.xml', 'SpeedCam.manifest', 'libSpeedCam.so', 'SpeedCam.pba',
                     'SpeedCam_ALL_Texts.zip', 'SpeedCam_ALL_Images.zip'}
            if set(previous['bundle']) != files:
                raise RuntimeError('Expected a complete camera bundle')
            dst.mkdir()
            for filename in sorted(files):
                content = (args.replay / 'SpeedCam' / filename).read_bytes()
                if hashlib.sha256(content).hexdigest() != previous['bundle'][filename]:
                    raise RuntimeError('Changed bundle file: ' + filename)
                (dst / filename).write_bytes(content)
            shutil.copytree(dst, out / 'SpeedCam')
            print('Different HMI binary:', previous['hashes']['HmiMain3D'] != before['HmiMain3D'], flush=True)
        elif not args.control:
            from build import build
            build(dst, emulator_title=True, camera_demo=args.cameras, render_test=args.render_test,
                  layout=out / 'SpeedCam.pba', trace=not (args.auto_test or args.fallback_test), mismatch=args.guest_mismatch,recovery=args.recovery_test,gps=args.gps)
            if args.fallback_test:
                (dst / 'SpeedCam.pba').rename(root / 'omitted.pba')
            if args.auto_test or args.fallback_test:
                shutil.copytree(dst, out / "SpeedCam")
        if args.gps:
            if args.gps=='route':
                (root/'cameras.txt').write_text(''.join(
                    f'{i+1},30.00192,{55+i*.01:.5f},1,40,1,270\\n' for i in range(12)).replace('\\n','\n'),encoding='ascii')
            else:
                shutil.copyfile(args.database,root/'cameras.txt')
            shutil.copyfile(ROOT / 'assets/sounds/bell.wav', root / 'bell.wav')
        subprocess.run([sys.executable, '-B', ROOT / 'tools/emulator/make_shim.py',
                        emu, base / 'images/shim.img', dst,
                        images / 'shim.img', *(['--empty'] if args.control else [])], check=True)
        if before != fingerprint(images):
            raise RuntimeError('Stock images differ before boot')
        @contextmanager
        def boot(suffix=''):
            rt = Runtime(str(root), env, str(root / 'runs'))

            def capture(name):
                frame = rt.screen_png()[0]
                if not frame:
                    raise RuntimeError('No frame: ' + name)
                (out / (suffix + name + '.png')).write_bytes(frame)

            def press(name):
                if name in ('LEFT', 'RIGHT'):
                    rt.rotor(1 if name == 'RIGHT' else -1)
                else:
                    rt.key(KEYS[name], 1)
                    time.sleep(.12)
                    rt.key(KEYS[name], 0)
                if (args.render_test or args.control) and name in ('PRESS', 'BACK'):
                    seqs = set()
                    until = time.monotonic() + .95
                    while time.monotonic() < until:
                        frame = rt.frame_bytes()
                        if frame:
                            seqs.add(frame[0])
                        time.sleep(.04)
                    return len(seqs)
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
                for _ in range(90):
                    time.sleep(1)
                    log = (root / 'logs/renderer.log').read_bytes()
                    if b'genericMain entered' in log.partition(b'libSpeedCam.so )')[2]:
                        raise RuntimeError('Unexpected HMI restart during boot')
                    if (args.control or b'ID=181 line=0 cell=0' in log) and b'auto power on' in log:
                        break
                else:
                    raise TimeoutError('No live counter model')
                if args.gps:
                    rt.mux.u.sendall(b'P=/opt/hmi/ID5/data/ro/Plugins/SpeedCam; D=/opt/speedcam; mkdir -p $D; cp $P/cameras.txt $D/; cp $P/bell.wav $D/; cp $P/nbt-speedcamsd $D/; chmod 755 $D/nbt-speedcamsd; chmod 644 $D/bell.wav; ls -l $D\n')
                    if args.menu_test and args.gps=='most':
                        rt.mux.u.sendall(b'mkdir -p /var/opt/SpeedCam; rm -f /var/opt/SpeedCam/cameras.deleted; echo "IDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam 22-12-2026 10:00" > /var/opt/SpeedCam/cameras.txt; echo "1,30.0,55.0,1,60,1,90" >> /var/opt/SpeedCam/cameras.txt; echo "2,30.1,55.1,106,0,1,90" >> /var/opt/SpeedCam/cameras.txt\n')
                    if args.gps=='route':
                        rt.mux.u.sendall(b'mkdir -p /var/opt/SpeedCam/umassTest\n')
                    time.sleep(18)
                    if args.gps=='most':
                        rt.mux.u.sendall(b'/opt/speedcam/nbt-speedcamsd --check /opt/speedcam/cameras.txt && echo DB_check_ok >> /dev/shmem/SpeedCam.log\n')
                time.sleep(5)
                if not args.control and not args.auto_test and not args.fallback_test:
                    rt.mux.u.sendall(b'cat /dev/shmem/SpeedCam.abi\n')
                    time.sleep(.8)
                    matches = re.findall(r'SCABI ([01])', ''.join(rt.mux.tail))
                    if not matches:
                        raise RuntimeError('No QNX capability decision')
                    decision = dict(native=bool(int(matches[-1])))
                    (out / (suffix + 'abi.json')).write_text(json.dumps(decision, indent=2))
                    if decision['native'] == args.guest_mismatch:
                        raise RuntimeError('Unexpected QNX profile decision: ' + str(decision))
                capture('initial')
                yield rt, capture, press
            finally:
                rt.stop()
                # On Windows the profiler holds boot-profile.csv until its last sample.
                for worker in set(threading.enumerate()) - existing:
                    worker.join(timeout=2)
                if (root / 'logs').exists():
                    shutil.copytree(root / 'logs', out / ('logs' + suffix))

        if args.auto_test:
            with boot() as (rt, capture, press):
                def current_log():
                    return (root / 'logs/renderer.log').read_text(encoding='utf8', errors='replace')
                fid = resolve_focus(current_log())
                for i in range(28 if args.gps=='route' else 8):
                    time.sleep(1)
                    capture('camera%d' % i)
                press('RIGHT')
                contexts = re.findall(r'GraphicalContext: StateID=(\d+), FocusIndex=(\d+)', current_log())
                if contexts[-1] != ('3', str(fid)):
                    raise RuntimeError('Unexpected focus')
                press('PRESS')
                time.sleep(1)
                capture('opened')
                if args.menu_test:
                    # Main menu: nearest cameras, motion/GPS, settings, database, diagnostics, about.
                    press('PRESS'); time.sleep(.6); capture('page0')
                    press('BACK'); capture('return0'); time.sleep(.4)
                    press('RIGHT'); press('PRESS'); time.sleep(.6); capture('page1')
                    press('BACK'); capture('return1'); time.sleep(.6)
                    # Settings submenu: warnings, cluster, overlay, sound.
                    press('RIGHT'); press('PRESS'); time.sleep(.6); capture('page2')
                    # Warnings page.
                    press('PRESS'); time.sleep(.6); capture('page_warnings')
                    press('PRESS'); capture('changed_a2'); press('PRESS')
                    press('RIGHT'); press('PRESS'); capture('distance_300')
                    press('RIGHT'); press('PRESS'); capture('distance_500')
                    press('RIGHT'); press('PRESS'); capture('distance_1000')
                    for name in ('threshold_1','threshold_10','threshold_20'):
                        press('RIGHT')
                        press('PRESS')
                        capture(name)
                    press('RIGHT')
                    press('PRESS')
                    capture('filter_off')
                    press('PRESS')
                    capture('filter_on')
                    # Only stationary and "other hazards" exist in the
                    # seeded user DB, so hidden rows are skipped.
                    press('RIGHT')
                    press('PRESS')
                    capture('filter_new_on')
                    press('PRESS')
                    capture('filter_new_off')
                    press('BACK'); capture('return_warnings'); time.sleep(.4)
                    # Cluster page.
                    press('RIGHT'); press('PRESS'); time.sleep(.6); capture('page3')
                    press('PRESS'); capture('changed_a3'); press('PRESS')
                    press('BACK'); capture('return3'); time.sleep(.4)
                    # Overlay page.
                    press('RIGHT'); press('PRESS'); time.sleep(.6); capture('page_overlay')
                    press('PRESS'); capture('changed_a8'); press('PRESS')
                    press('BACK'); capture('return_overlay'); time.sleep(.4)
                    # Sound page.
                    press('RIGHT'); press('PRESS'); time.sleep(.6); capture('page4')
                    press('PRESS'); capture('changed_a4'); press('PRESS')
                    press('BACK'); capture('return4'); time.sleep(.4)
                    # Back to the main menu; focus remains on Settings.
                    press('BACK'); capture('return_settings'); time.sleep(.4)
                    # Database page.
                    press('RIGHT'); press('PRESS'); time.sleep(.6); capture('page5')
                    press('PRESS')
                    time.sleep(2.5)
                    capture('db_updated')
                    press('RIGHT'); press('PRESS')
                    time.sleep(10)
                    capture('db_builtin')
                    press('RIGHT'); press('PRESS')
                    time.sleep(.6)
                    capture('db_delete_confirm')
                    press('BACK'); capture('return5'); time.sleep(.4)
                    # Diagnostics and about pages.
                    press('RIGHT'); press('PRESS'); time.sleep(.6); capture('page6')
                    press('BACK'); capture('return6'); time.sleep(.4)
                    press('RIGHT'); press('PRESS'); time.sleep(.6); capture('page7')
                    press('BACK'); capture('return7'); time.sleep(.4)
                    # After the built-in database replaced the two-record user
                    # DB, reopen warnings and verify its rows were rebuilt.
                    for _ in range(3):
                        press('LEFT')
                    press('PRESS'); time.sleep(.6)
                    press('PRESS'); time.sleep(.8)
                    capture('filter_rows_rebuilt')
                    press('BACK'); time.sleep(.4)
                    press('BACK'); time.sleep(.4)
                    press('BACK'); time.sleep(2)
                    capture('back')
                import collections
                rt.mux.tail = collections.deque(maxlen=16384)
                rt.mux.u.sendall(b'cat /dev/shmem/SpeedCam.log\n')
                time.sleep(1)
                if args.gps=='route':
                    rt.mux.tail.clear()
                    rt.mux.u.sendall(b'cat /var/opt/SpeedCam/umassTest/SpeedCam.log\n')
                    time.sleep(2)
                validated='DB_check_ok' in ''.join(rt.mux.tail)
                events = re.findall(r'SC0[345]0 \d+ pid=\d+ [^\r\n]+', ''.join(rt.mux.tail))
                (out/'events.txt').write_text('\n'.join(events),encoding='utf8')
            log = (out / 'logs/renderer.log').read_text(encoding='utf8', errors='replace')
            hmi = hmi_diagnostics(log)
            checks = dict(stock=before == fingerprint(images) == fingerprint(base / 'images'),
                          controller=log.count('padStateID(3801)') == 1,
                          focus=re.findall(r'GraphicalContext: StateID=(\d+), FocusIndex=(\d+)', log)[-1] == ('3', str(fid)),
                          visible=re.findall(r'Sending VISIBLE=(\d) event to 10 ', log) == ['1', '0'],
                          single_start=hmi['after_plugin'] == 0 and bool(hmi['starts']))
            if args.menu_test:
                messages='\n'.join(events)
                checks['actions']=all('option %d='%i in messages for i in [0,1,2,4,5])
                checks['filter']=all(x in messages for x in ('filter mask=62','filter mask=63','filter mask=4159'))
                checks['filter_rows']=all(x in messages for x in ('filter rows mask=0x1001','filter rows mask=0x1FD5'))
                checks['display']='display option=6' in messages and 'saved=0' not in messages and 'saved=1' in messages
                checks['visible']=all(('Sending VISIBLE=1 event to %d '%i) in log for i in list(range(10,20))+[50])
                checks['wide_screens']=(all(('Adding component (wideHmiState). RemoteId: 21.%d '%i) in log
                                            for i in (10,12,13,14,15,16,17,18,19,50)) and
                                        'Adding component (hmiState). RemoteId: 21.11 ' in log)
                checks['no_test_states']=not any(('Sending VISIBLE=1 event to %d '%i) in log for i in (51,52))
                checks['clean_renderer']='Unknown remote id' not in log
                checks['db_newer']=all(x in messages for x in (
                    'DB count=2 error=0 source=2', 'date=22-12-2026 10:00',
                    'path=/var/opt/SpeedCam/cameras.txt'))
                checks['db_update']=all(x in messages for x in (
                    'menu db action=2 ok=1', 'DB op=2 start', 'DB op=2 result=8',
                    'DB import action=2 result=8 reason=not_found'))
                checks['db_builtin']=all(x in messages for x in (
                    'menu db action=4 ok=1', 'DB op=4 start', 'DB op=4 result=2',
                    'DB builtin path=/opt/speedcam/cameras.txt result=ok',
                    'DB count=208190 error=0 source=1', 'date=21-12-2026 16:50'))
                checks['db_delete_confirm']=all(x in messages for x in (
                    'menu db delete confirm', 'db confirm=1'))
            if args.recovery_test:
                messages='\n'.join(events)
                checks.update(delayed='test-service-pending' in messages, saved='order copies=1' in messages,
                              repeated='test repeat registration' in messages,
                              resumed='resume gap' in messages, restored='lost tile' in messages and
                              'ready controller=3801 added=0' in messages)
            if args.gps:
                status=' '.join(events)
                checks['daemon']='daemon started' in status and bool(re.search('gps state=[12]',status))
                if args.gps=='route':
                    checks['route']=bool(re.search('gps state=2.*gps state=1.*gps state=2',status))
                    checks['usb']=all(x in status for x in ('create version=0.7.15','spawn=-1','GPS rx=', 'daemon started'))
                    checks['car_gps']=all(x in status for x in ('mode=fallback receiver=-1','mode=3D receiver=1 sats=9 fixCode=3','mode=fallback receiver=3','rx=8 accepted=3'))
                    checks['compass']=bool(re.search(r'203=[1-9]\d* .*compass=\d+',status))
                    checks['camera']=all(x in status for x in ('match id=', 'overspeed=1','reason=passed'))
                else:
                    checks['most']='MOST link=up' in status
                    checks['database']=bool(re.search(r'DB count=[1-9]\d* error=0',status))
                    checks['validator']=validated

            bundle = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in dst.iterdir()}
            (out / 'report.json').write_text(json.dumps(dict(checks=checks, bundle=bundle, hashes=before,
                                                 hmi=hmi, database_sha256=hashlib.sha256((root/'cameras.txt').read_bytes()).hexdigest() if args.gps else None,
                                                 previous_hmi=previous['hashes']['HmiMain3D'] if args.replay else None), indent=2))
            if not all(checks.values()):
                raise RuntimeError(str(checks))
            return
        if args.guest_mismatch or args.fallback_test:
            with boot() as (rt, capture, press):
                time.sleep(6)
                capture('fallback')
            log = (out / 'logs/renderer.log').read_text(encoding='utf8', errors='replace')
            ticks = log.count('ID=181 line=0 cell=0')
            hmi = hmi_diagnostics(log)
            checks = dict(stock=before == fingerprint(images) == fingerprint(base / 'images'),
                          registered='registering pad content by SpeedCam.180' in log,
                          no_native='padStateID(3801)' not in log,
                          single_start=hmi['after_plugin'] == 0 and bool(hmi['starts']), live=ticks >= 6)
            print(checks, ticks, flush=True)
            (out / 'report.json').write_text(json.dumps(dict(checks=checks, ticks=ticks, hashes=before, plugin=hashlib.sha256((dst/'libSpeedCam.so').read_bytes()).hexdigest()), indent=2))
            if not all(checks.values()):
                raise RuntimeError('Guest fallback failed')
            return
        if args.control:
            with boot() as (rt, capture, press):
                time.sleep(27)
                opened = press('PRESS')
                time.sleep(3)
                capture('media')
                time.sleep(3)
                returned = press('BACK')
                time.sleep(1.7)
                capture('home')
                for _ in range(3):
                    press('RIGHT')
                time.sleep(1)
                capture('page2')
            log = (out / 'logs/renderer.log').read_text(encoding='utf8', errors='replace')
            control = dict(open_frames=opened, back_frames=returned, original=fingerprint(base / 'images'),
                           guest=fingerprint(images), stock=before, starts=log.count('genericMain entered'))
            (out / 'report.json').write_text(json.dumps(control, indent=2))
            if 'libSpeedCam.so' in log or control['starts'] != 1 or not control['guest'] == before == control['original']:
                raise RuntimeError('Invalid control session')
            return
        if args.cameras:
            exercise(boot, root, images, emu, base, dst, out, fingerprint, before, args.render_test)
            return
        with boot() as (rt, capture, press):
            changes = []
            previous = None
            header = None
            seqs = []
            masks = []
            start = time.monotonic()
            while time.monotonic() - start < args.seconds:
                time.sleep(.15)
                frame = rt.frame_bytes()
                if not frame:
                    continue
                seq, w, h, rgb = frame
                if (w, h) != (1280, 480):
                    raise RuntimeError('Expected 1280x480 ID6L')
                # Independently track both parts of the middle card.
                def region(top, bottom):
                    return b''.join(rgb[(w*y+478)*3:(w*y+802)*3] for y in range(top, bottom))
                current = region(65, 110)
                if header is None:
                    header = current
                if header != current:
                    raise RuntimeError('Title changed during counter test')
                crop = region(180, 290)
                if crop != previous:
                    previous = crop
                    changes.append(round(time.monotonic() - start, 2))
                    seqs.append(seq)
                    masks.append(hashlib.sha256(bytes(x > 150 for x in crop[1::3])).hexdigest())
                    capture('tick-%02d' % (len(changes)-1))
                    print(changes[-1], seq, flush=True)
            (out / 'changes.json').write_text(json.dumps(changes))
            # A different plugin load order may allocate a different focus ID.
            # Do not send PRESS unless SpeedCam owns the ID on this boot.
            def renderer():
                return (root / 'logs/renderer.log').read_text(encoding='utf8', errors='replace')
            focus_id = resolve_focus(renderer())
            # A corrupted glyph atlas can draw solid boxes even while RHMI ticks.
            after = []
            def check_digits():
                frame = rt.frame_bytes()
                if not frame:
                    raise RuntimeError('No frame after Back')
                pixels = frame[3]
                ink = [(x, y) for y in range(180, 290) for x in range(478, 802)
                       if pixels[(1280*y+x)*3+1] > 150]
                after.append(ink)
                area = len({x for x, _ in ink}) * len({y for _, y in ink})
                return 0 if not area else round(len(ink) / area, 3)

            coverage = {}
            for name, key in [('focus', 'RIGHT'), ('away', 'LEFT'), ('refocus', 'RIGHT'),
                              ('opened', 'PRESS'), ('back', 'BACK'),
                              ('reopened', 'PRESS'), ('returned', 'BACK'), ('end', 'LEFT')]:
                if key == 'PRESS':
                    contexts = re.findall(r'GraphicalContext: StateID=(\d+), FocusIndex=(\d+)', renderer())
                    if not contexts or contexts[-1] != ('3', str(focus_id)):
                        raise RuntimeError('SpeedCam is not focused')
                press(key)
                time.sleep(1)
                capture(name)
                if name in ('focus', 'back', 'returned', 'end'):
                    coverage[name] = check_digits()
            time.sleep(3)
            capture('resumed')
            coverage['resumed'] = check_digits()
        log = (out / 'logs/renderer.log').read_text(encoding='utf8', errors='replace')
        ids = re.findall(r'mainStateID\(3\) , padStateID\((\d+)\)', log)
        ticks = [int(x)-100 for x in re.findall(r'ID=181 line=0 cell=0 .*?TEXT_ID: (\d+)', log)]
        print('Pads:', ids, 'Model updates:', len(ticks), 'Body frames:', len(changes))
        original = fingerprint(base / 'images')
        guest = fingerprint(images)
        visibility = re.findall(r'Sending VISIBLE=(\d) event to 10 \(stateId=(\d+)\)', log)
        contexts = re.findall(r'GraphicalContext: StateID=(\d+), FocusIndex=(\d+)', log)
        stats = dict(profile="ID6 Light ARM", focus_id=focus_id, ink_coverage=coverage, visibility=visibility, contexts=contexts, original_images=before, source_unchanged=original == before,
                     guest_after=guest, pads=ids, ticks=ticks, body_times=changes, unique_masks=len(set(masks)), stable_header=header is not None, frame_seq=seqs,
                     starts=log.count('genericMain entered'),
                     speech_updates=log.count('New RHMICommand:'))
        (out / 'report.json').write_text(json.dumps(stats, indent=2))
        if original != before or guest != before:
            raise RuntimeError('Unexpected change in stock files')
        if stats['starts'] != 1 or 'IDEMU_HMI_EXIT' in (out / 'logs/console.log').read_text(errors='replace'):
            raise RuntimeError('Unexpected HMI restart')
        if 'duplicate use of CID' in log or not header or max(header) < 150:
            raise RuntimeError('Missing or conflicting native title')
        if ids.count('3801') != 1 or len(ids) != len(set(ids)) or len(ids) < 2:
            raise RuntimeError('Unexpected pad registrations')
        if [v for v, state in visibility] != ['1','0','1','0'] or len(set(state for v,state in visibility)) != 1:
            raise RuntimeError('Missing SpeedCam open/back cycle')
        if contexts[-1] != ('3', '7599') or contexts.count(('3', str(focus_id))) < 4:
            raise RuntimeError('Focus did not return to the expected tile')
        if after[-2] == after[-1]:
            raise RuntimeError('No counter update after returning home')
        if not all(0 < fraction < .85 for fraction in coverage.values()):
            raise RuntimeError('Missing or solid-box counter glyphs: ' + str(coverage))
        if args.seconds >= 65 and (59, 0) not in zip(ticks, ticks[1:]):
            raise RuntimeError('Counter did not wrap')
        if len(set(masks)) < min(55, args.seconds * .8) or len(changes) < args.seconds * .85 or max(b-a for a,b in zip(changes, changes[1:])) > 2.2:
            raise RuntimeError('Body stalled during idle observation')


if __name__ == '__main__':
    main()
