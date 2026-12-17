"""Host regression checks for 6WB output and the CID window mock (MinGW on PATH or HOST_CXX)."""
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tests'))
from run_all import find_cxx

out = ROOT / 'build'
out.mkdir(exist_ok=True)
cxx = find_cxx()
if not cxx:
    sys.exit('No C++ compiler found; set HOST_CXX or put MinGW g++ on PATH')
env = dict(os.environ)
env['PATH'] = str(cxx.parent) + os.pathsep + env.get('PATH', '')
osd = (ROOT / 'daemon/osd.hpp').read_text('utf8')
logic = (ROOT / 'daemon/outputs.hpp').read_text('utf8').split('struct Outputs {')[0].replace('#include "osd.hpp"', '')
(out / 'test_window.inc').write_text(osd + '\n' + logic + '\n}\n', encoding='utf8')
inc = ['-Ibuild', '-Idaemon/vendor', '-Idaemon', '-Itests', '-Irhmiapp']
for name, extra in [('test_window', []),
                    ('test_outputs', ['daemon/vendor/cluster/hud_terminal.cpp',
                                      'daemon/vendor/most/client.cpp', 'tests/fake_dsi_client.cpp'])]:
    dest = out / (name + '.exe')
    cmd = [str(cxx), '-std=c++11', '-DSPEEDCAM_HOST_TEST', '-include', 'tests/gps_mingw.hpp', *inc,
           'tests/' + name + '.cpp', *extra, '-o', str(dest), '-pthread']
    subprocess.run(cmd, cwd=ROOT, env=env, check=True)
    subprocess.run([str(dest)], cwd=ROOT, env=env, check=True)
