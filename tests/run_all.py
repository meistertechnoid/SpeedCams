"""Build and run every host-side test (no QNX, IDEmu or target vehicle needed)."""
import glob
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'build' / 'host-tests'
INC = ['-I' + str(ROOT / 'daemon' / 'vendor'), '-I' + str(ROOT / 'daemon'), '-I' + str(ROOT / 'tests'),
       '-I' + str(ROOT / 'rhmiapp')]


def find_cxx():
    env = os.environ.get('HOST_CXX') or os.environ.get('CXX')
    if env and Path(env).exists():
        return Path(env)
    for name in ('g++', 'c++', 'clang++'):
        p = shutil.which(name)
        if p:
            return Path(p)
    patterns = [
        r'C:\Program Files\JetBrains\CLion*\bin\mingw\bin\g++.exe',
        r'C:\msys64\mingw64\bin\g++.exe',
        r'C:\msys64\ucrt64\bin\g++.exe',
        r'C:\mingw64\bin\g++.exe',
    ]
    for pat in patterns:
        hits = glob.glob(pat)
        if hits:
            return Path(hits[0])
    return None


def main():
    cxx = find_cxx()
    if not cxx:
        print('No C++ compiler found. Put MinGW g++ on PATH or set HOST_CXX.')
        return 2
    OUT.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env['PATH'] = str(cxx.parent) + os.pathsep + env.get('PATH', '')
    env['HOST_CXX'] = str(cxx)
    osd = (ROOT / 'daemon/osd.hpp').read_text('utf8')
    logic = (ROOT / 'daemon/outputs.hpp').read_text('utf8').split('struct Outputs {')[0].replace('#include "osd.hpp"', '')
    # The generated window test lives in build/ so "../rhmiapp/..." resolves from the repository root.
    (ROOT / 'build' / 'test_window.inc').write_text(osd + '\n' + logic + '\n}\n', encoding='utf8')
    tests = [
        ('test_lm_geometry', [], []),
        ('test_overlay_watch', [], []),
        ('test_overlay_safety', [], []),
        ('test_sound_wav', [], []),
        ('test_interface_icons', [], []),
        ('test_localization', [], []),
        ('test_radar_layout', [], []),
        ('test_pill', [], []),
        ('test_cluster_layout', [], []),
        ('test_camera_text', [], []),
        ('test_nav_fallback', [], []),
        ('test_6wb', [], ['daemon/vendor/cluster/hud_terminal.cpp', 'daemon/vendor/most/client.cpp',
                          'tests/fake_dsi_client.cpp']),
        ('test_outputs', ['-DSPEEDCAM_HOST_TEST'], ['daemon/vendor/cluster/hud_terminal.cpp',
                                                   'daemon/vendor/most/client.cpp', 'tests/fake_dsi_client.cpp']),
        ('test_hud', [], ['daemon/vendor/cluster/hud_terminal.cpp', 'daemon/vendor/most/client.cpp',
                          'tests/fake_dsi_client.cpp']),
        ('test_window', ['-DSPEEDCAM_HOST_TEST', '-I' + str(ROOT / 'build')],
         []),
        ('test_cluster_integration', ['-DSPEEDCAM_HOST_TEST'],
         ['daemon/vendor/cluster/hud_terminal.cpp', 'daemon/vendor/most/client.cpp', 'tests/fake_dsi_client.cpp']),
        ('test_hud_terminal', [], ['daemon/vendor/cluster/hud_terminal.cpp', 'daemon/vendor/most/client.cpp',
                                   'tests/fake_dsi_client.cpp']),
        ('test_most_client', [], ['daemon/vendor/most/client.cpp', 'tests/fake_dsi_client.cpp']),
        ('test_most_consumers', [], ['daemon/vendor/most/client.cpp', 'tests/fake_dsi_client.cpp',
                                     'daemon/vendor/car/gps.cpp', 'daemon/vendor/car/geoid.cpp',
                                     'daemon/vendor/cluster/hud_terminal.cpp']),
        ('test_camera_tracker', [], ['daemon/cameras/camera_database.cpp', 'daemon/cameras/camera_tracker.cpp']),
        ('test_route_replay', [], ['daemon/cameras/camera_database.cpp', 'daemon/cameras/camera_tracker.cpp']),
        ('test_speedcam', [], ['daemon/cameras/camera_database.cpp', 'daemon/cameras/camera_tracker.cpp']),
        ('test_car_gps', [],
         ['daemon/vendor/car/gps.cpp', 'daemon/vendor/car/geoid.cpp', 'daemon/vendor/most/client.cpp',
          'tests/fake_dsi_client.cpp']),
    ]
    failures = []
    def run(label, cmd, **kw):
        print('==>', label, flush=True)
        r = subprocess.run(cmd, cwd=ROOT, env=env, **kw)
        if r.returncode != 0:
            failures.append(label)
            print('FAIL:', label, flush=True)
        return r.returncode == 0

    for name, extra, sources in tests:
        dest = OUT / (name + '.exe')
        cmd = [str(cxx), '-std=c++11', '-O1', '-include', 'tests/gps_mingw.hpp', '-Itests', *INC, *extra,
               str(ROOT / 'tests' / (name + '.cpp')),
               *[str(ROOT / s) for s in sources], '-o', str(dest), '-pthread']
        if run('build ' + name, cmd):
            run(name, [str(dest)])

    py_tests = [
        ('test_rhmi_menu.py', []),
        ('test_car_sim.py', []),
        ('check_thresholds.py', []),
        ('check_paths.py', []),
        ('check_links.py', []),
        ('check_usb_r3_mingw.py', []),
        ('check_build_id.py', []),
        ('check_icons.py', []),
    ]
    for script, args in py_tests:
        run(script, [sys.executable, '-X', 'utf8', '-B', str(ROOT / 'tests' / script), *args])

    if failures:
        print('FAILED:', ', '.join(failures))
        return 1
    print('All host tests OK (%d C++ tests, %d Python tests)' % (len(tests), len(py_tests)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
