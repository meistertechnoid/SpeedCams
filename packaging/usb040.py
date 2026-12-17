"""Package the exact seven files of a verified IDEmu run."""
import hashlib
import json
from pathlib import Path
import sys
import zipfile
from package import crc

here = Path(__file__).resolve().parent
root = here.parent
report = json.loads((root/'docs/usb-0.4.0/native.json').read_text('utf8'))
src = Path(sys.argv[1]) if len(sys.argv)>1 else root/'build/run-20261217-084412/SpeedCam'
files = 'libSpeedCam.so SpeedCam.xml SpeedCam.manifest SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip SpeedCam.pba nbt-speedcamsd'
data = {f:(src/f).read_bytes() for f in files.split()}
if not all(report['checks'].values()) or report['bundle'] != {
        f:hashlib.sha256(b).hexdigest() for f,b in data.items()}:
    raise SystemExit('Not the verified 0.4.0 payload')
if b'MOST started' not in data['nbt-speedcamsd'] or not report['checks'].get('most'):
    raise ValueError('Expected native GPS build')
manual = here/'MANUAL-0.4.0.md'
checks = '\n'.join(f'{crc(b)} {len(b)} {f}' for f,b in data.items())
import re
body=re.sub(r'(?m)^\d+ \d+ libSpeedCam.so\n(?:\d+ \d+ [^\n]+\n)+',checks+'\n',manual.read_text('utf8'))
manual.write_bytes(body.encode('utf8'))
data[manual.name]=manual.read_bytes()
for name in files.split():
    expected = f'{crc(data[name])} {len(data[name])} {name}'
    if expected not in data['MANUAL-0.4.0.md'].decode('utf8').splitlines():
        raise ValueError('Incorrect manual checksum: '+name)
data['LICENSE.md'] = (root/'LICENSE.md').read_bytes()
data['SHA256SUMS'] = ''.join(hashlib.sha256(b).hexdigest()+'  '+f+'\n'
                             for f,b in data.items()).encode('ascii')
out = root/'build/SpeedCam-0.4.0-USB.zip'
with zipfile.ZipFile(out, 'w') as archive:
    for name,b in data.items():
        archive.writestr(zipfile.ZipInfo(name, (2026,12,17,0,0,0)), b, zipfile.ZIP_DEFLATED)
print(out, hashlib.sha256(out.read_bytes()).hexdigest())
