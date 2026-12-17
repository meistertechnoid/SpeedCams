"""Package the exact six files of a verified IDEmu run."""
import hashlib
import json
from pathlib import Path
import sys
import zipfile
from package import crc

here = Path(__file__).resolve().parent
root = here.parent
report = json.loads((root/'docs/id6-capabilities/replay.json').read_text('utf8'))
src = Path(sys.argv[1]) if len(sys.argv)>1 else root/'build/run-20261216-154913/SpeedCam'
files = 'libSpeedCam.so SpeedCam.xml SpeedCam.manifest SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip SpeedCam.pba'
data = {f:(src/f).read_bytes() for f in files.split()}
if not all(report['checks'].values()) or report['bundle'] != {
        f:hashlib.sha256(b).hexdigest() for f,b in data.items()}:
    raise SystemExit('Not the verified 0.2.2 payload')
checks = '\n'.join(f'    verify "$1/{f}" {crc(b)} {len(b)}' for f,b in data.items())
script = (here/'usb022.sh.in').read_text('utf8').replace('@CHECKS@', checks)
data['speedcam.sh'] = script.encode('ascii')
data['INSTALL-USB.md'] = (here/'INSTALL-0.2.2.md').read_bytes()
data['MANUAL-0.2.2.md'] = (here/'MANUAL-0.2.2.md').read_bytes()
data['LICENSE.md'] = (root/'LICENSE.md').read_bytes()
data['SHA256SUMS'] = ''.join(hashlib.sha256(b).hexdigest()+'  '+f+'\n'
                             for f,b in data.items()).encode('ascii')
out = root/'build/SpeedCam-0.2.2-USB.zip'
with zipfile.ZipFile(out, 'w') as archive:
    for name,b in data.items():
        archive.writestr(zipfile.ZipInfo(name, (2026,12,16,0,0,0)), b, zipfile.ZIP_DEFLATED)
print(out, hashlib.sha256(out.read_bytes()).hexdigest())
