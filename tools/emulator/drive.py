"""IDEmu-only SpeedCam focus and cold-start acceptance checks."""
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time


def resolve_focus(log):
    ids = set(re.findall(r"Found existing FID (\d+) for <app 'SpeedCam', RemoteId: 1>", log))
    if len(ids) != 1:
        raise RuntimeError('Missing or ambiguous SpeedCam FID')
    fid = ids.pop()
    if f'appUUID="SpeedCam", hookState=1, focusId={fid},' not in log:
        raise RuntimeError('Focus does not match RHMI registration')
    return int(fid)


def position(rt):
    rt.mux.u.sendall(b'cat /dev/shmem/SpeedCam.observed\n')
    time.sleep(1)
    values = re.findall(r'SCO (\d+)', ''.join(rt.mux.tail))
    if not values:
        raise RuntimeError('Missing observed position')
    return int(values[-1])


def render_stats(rt):
    rt.mux.u.sendall(b'cat /dev/shmem/SpeedCam.stats\n')
    time.sleep(.65)
    matches = re.findall(r'SCST ((?:\d+ ){10}\d+)', ''.join(rt.mux.tail))
    if not matches:
        raise RuntimeError('No rendering statistics')
    keys = 'tick frames fields hidden_menu hidden_page resumes unchanged releases loads closes error'.split()
    return dict(zip(keys, map(int, matches[-1].split())))


def render_scenario(rt, capture, press, renderer):
    samples = {'idle': render_stats(rt)}
    if re.findall(r'GraphicalContext: StateID=(\d+), FocusIndex=(\d+)', renderer())[-1] != ('3', '7599'):
        raise RuntimeError('Media is not focused')
    samples['open_frames'] = press('PRESS')
    time.sleep(2)
    capture('media')
    samples['media'] = render_stats(rt)
    time.sleep(3)
    samples['media_end'] = render_stats(rt)
    samples['back_frames'] = press('BACK')
    time.sleep(1)
    capture('home')
    samples['home'] = render_stats(rt)
    for _ in range(3):
        press('RIGHT')
    time.sleep(1)
    capture('page2')
    samples['page2'] = render_stats(rt)
    time.sleep(3)
    samples['page2_end'] = render_stats(rt)
    for _ in range(3):
        press('LEFT')
    time.sleep(1)
    capture('page1')
    samples['page1'] = render_stats(rt)
    return samples


def verify_render(samples):
    for name, skip in [('media', 'hidden_menu'), ('page2', 'hidden_page')]:
        start, end = samples[name], samples[name + '_end']
        if end[skip] - start[skip] < 2 or any(start[k] != end[k] for k in ('frames', 'fields')):
            raise RuntimeError('Hidden tile was not idle in ' + name)
    if min(samples['open_frames'], samples['back_frames']) < 2:
        raise RuntimeError('No media transition')
    idle = samples['idle']
    if (idle['releases'], idle['loads'], idle['closes'], idle['error']) != (2, 3, 2, 0) or not idle['unchanged'] or idle['fields'] >= 5*idle['tick']:
        raise RuntimeError('Rebind or deduplication failed')
    if samples['home']['resumes'] <= samples['media']['resumes'] or samples['page1']['frames'] <= samples['page2_end']['frames']:
        raise RuntimeError('Missing resume')


def exercise(boot, root, images, emu, base, dst, out, fingerprint, before, render_test=False):
    report = dict(stock=before, boots=[], persistence='SpeedCam.position via IDEmu host')
    for cycle in range(2):
        if cycle:
            # Only rebuild our own test volume. No replay of iDrive inputs.
            (images / 'shim.img').rename(root / 'first-shim.img')
            subprocess.run([sys.executable, '-B', Path(__file__).with_name('make_shim.py'),
                            emu, base / 'images/shim.img', dst, images / 'shim.img'], check=True)
        with boot(str(cycle)) as (rt, capture, press):
            def renderer():
                return (root / 'logs/renderer.log').read_text(encoding='utf8', errors='replace')

            fid = resolve_focus(renderer())
            first = position(rt)
            if cycle and render_test:
                time.sleep(8)
            if not cycle:
                for i in range(25):
                    if render_test and i == 9:
                        check = render_stats(rt)
                        print(check, flush=True)
                        if check['error']:
                            raise RuntimeError(f"Lifecycle failed: {check}")
                    capture('state%02d' % i)
                    time.sleep(1)
                if render_test:
                    report['render'] = render_scenario(rt, capture, press, renderer)
            for key in (['RIGHT', 'RIGHT'] if cycle else ['RIGHT']):
                press(key)
            capture('focused')
            contexts = re.findall(r'GraphicalContext: StateID=(\d+), FocusIndex=(\d+)', renderer())
            if contexts[-1] != ('3', str(fid)):
                raise RuntimeError('Wrong tile focused')
            for key in (['PRESS', 'BACK'] if cycle else ['MENU', 'E', 'PRESS']):
                press(key)
                capture(key)
            time.sleep(3)
            last = position(rt)
            if render_test and cycle:
                report['after_restart'] = render_stats(rt)
            if not cycle:
                pref = out / 'SpeedCam.position'
                pref.write_text(f'SC1 {last}\n', encoding='ascii')
                shutil.copyfile(pref, dst / pref.name)
        logs = out / ('logs' + str(cycle))
        log = (logs / 'renderer.log').read_text(encoding='utf8', errors='replace')
        visibility = re.findall(r'Sending VISIBLE=(\d) event to 10 \(stateId=(\d+)\)', log)
        contexts = re.findall(r'GraphicalContext: StateID=(\d+), FocusIndex=(\d+)', log)
        pads = re.findall(r'mainStateID\(3\) , padStateID\((\d+)\)', log)
        result = dict(focus_id=fid, predecessor=[first, last], contexts=contexts, pads=pads,
                      visibility=visibility, starts=log.count('genericMain entered'),
                      guest=fingerprint(images), original=fingerprint(base / 'images'))
        report['boots'].append(result)
        (out / 'report.json').write_text(json.dumps(report, indent=2))
        print('Boot', cycle, 'FID', fid, 'position', first, last, flush=True)
        if result['guest'] != before or result['original'] != before:
            raise RuntimeError('Stock files changed')
        if result['starts'] != 1 or 'IDEMU_HMI_EXIT' in (logs / 'console.log').read_text(errors='replace'):
            raise RuntimeError('HMI restarted')
        if pads.count('3801') != 1 or len(set(pads)) != len(pads) or 'duplicate use of CID' in log:
            raise RuntimeError('Incorrect pad registration')
        if (first, last) != (2157 if cycle else 2156, 2157):
            raise RuntimeError('Move or recovery failed')
        if cycle and (visibility != [('1', '50000'), ('0', '50000')] or contexts[-1] != ('3', str(fid))):
            raise RuntimeError('Open/Back failed')
    if render_test:
        verify_render(report['render'])
        restarted = report['after_restart']
        if (restarted['loads'], restarted['closes'], restarted['error']) != (3, 2, 0):
            raise RuntimeError('Missing rebind after cold restart')
