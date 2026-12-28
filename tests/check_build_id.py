"""Deterministic content build ID and shared plugin/daemon definition checks."""
import importlib.util
import os
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('speedcam_build', ROOT / 'tools/build/build.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

files = mod.build_id_files()
assert files, 'build ID sources must not be empty'
paths = [p for p, _ in files]
assert paths == sorted(paths), 'build ID file list must be sorted'
assert all('build' not in Path(p).parts and '.git' not in Path(p).parts for p in paths)
for required in ('rhmiapp/SpeedCam.cpp', 'rhmiapp/gps.hpp', 'daemon/main.cpp', 'daemon/vendor/cluster/hud_terminal.cpp'):
    assert required in paths, required

h1 = mod.build_id()
h2 = mod.build_id()
assert len(h1) == 64 and h1 == h2 and all(c in '0123456789abcdef' for c in h1)

# The hash depends only on relative paths and contents, not mtimes, and changes
# when a file is added or its content changes.
with tempfile.TemporaryDirectory() as td:
    root = Path(td)
    (root / 'rhmiapp').mkdir()
    (root / 'daemon').mkdir()
    (root / 'assets/icons').mkdir(parents=True)
    a = root / 'rhmiapp/a.hpp'
    b = root / 'daemon/main.cpp'
    c = root / 'assets/icons/55000.png'
    a.write_bytes(b'alpha')
    b.write_bytes(b'beta')
    c.write_bytes(b'\x00\x01')
    e1 = mod.build_id_files(root)
    x1 = mod.content_hash(root, e1)
    time.sleep(0.02)
    os.utime(a, None)
    old = a.stat().st_mtime_ns
    a.write_bytes(b'alpha')
    os.utime(a, ns=(old, old))
    e2 = mod.build_id_files(root)
    assert [p for p, _ in e1] == [p for p, _ in e2]
    assert mod.content_hash(root, e2) == x1
    b.write_bytes(b'beta2')
    assert mod.content_hash(root, mod.build_id_files(root)) != x1
    (root / 'daemon/extra.hpp').write_bytes(b'gamma')
    e3 = mod.build_id_files(root)
    assert [p for p, _ in e3] == ['assets/icons/55000.png', 'daemon/extra.hpp', 'daemon/main.cpp', 'rhmiapp/a.hpp']

gps = (ROOT / 'rhmiapp/gps.hpp').read_text('utf8')
assert 'SC_BUILD_ID' in gps and '0.7.1-20261219' not in gps
build_src = (ROOT / 'tools/build/build.py').read_text('utf8')
assert build_src.count('SC_BUILD_ID=') >= 3 or 'build_flag' in build_src
assert 'build_flag' in build_src and '[build_flag' in build_src
assert 'runtime_bundle=True' in build_src and 'SHA256SUMS' in build_src
with tempfile.TemporaryDirectory() as td:
    bundle = Path(td)
    for name in mod.RUNTIME_FILES:
        (bundle / name).write_bytes(('test:' + name).encode())
    mod.write_bundle_info(bundle, 'test-build-id')
    sums = (bundle / 'SHA256SUMS').read_text('utf8').splitlines()
    assert len(sums) == len(mod.RUNTIME_FILES)
    assert all(len(row.split()[0]) == 64 for row in sums)
    info = (bundle / 'BUILD.txt').read_text('utf8')
    assert 'Build ID: test-build-id' in info and 'cameras.txt' in info and 'bell.wav' in info
print('build id OK:', h1[:16])
