"""Package the exact six files of a verified IDEmu run."""
import hashlib
import json
from pathlib import Path
import sys
import zipfile
from package import crc

here = Path(__file__).resolve().parent
root = here.parent
report = json.loads((root/'docs/usb-0.3.0/native.json').read_text('utf8'))
src = Path(sys.argv[1]) if len(sys.argv)>1 else root/'build/run-20261216-210137/SpeedCam'
files = 'libSpeedCam.so SpeedCam.xml SpeedCam.manifest SpeedCam_ALL_Images.zip SpeedCam_ALL_Texts.zip SpeedCam.pba'
data = {f:(src/f).read_bytes() for f in files.split()}
if not all(report['checks'].values()) or report['bundle'] != {
        f:hashlib.sha256(b).hexdigest() for f,b in data.items()}:
    raise SystemExit('Not the verified 0.3.0 payload')
checks = '\n'.join(f'    verify "$1/{f}" {crc(b)} {len(b)}' for f,b in data.items())
if b'test-delay' in data['libSpeedCam.so'] or b'SC030' not in data['libSpeedCam.so']:
    raise SystemExit('Expected production SpeedCam 0.3.0')
script = (here/'usb022.sh.in').read_text('utf8').replace('@CHECKS@', checks)
script = script.replace('0.2.2 USB','0.3.0 USB').replace('the two supported','the supported')
marker = '        payload "$1"'
assert script.count(marker)==1
script = script.replace(marker,'''        case "$(cksum < "$1/libSpeedCam.so")" in
            *3640482474*)
                verify "$1/libSpeedCam.so" 3640482474 32186
                verify "$1/SpeedCam.manifest" 1889154949 557
                verify "$1/SpeedCam.xml" 313580345 1229
                verify "$1/SpeedCam.pba" 1040646221 2272
                verify "$1/SpeedCam_ALL_Images.zip" 161740324 1006
                verify "$1/SpeedCam_ALL_Texts.zip" 1822052938 1448;;
            *2058816590*)
                verify "$1/libSpeedCam.so" 2058816590 26326
                verify "$1/SpeedCam.manifest" 1889154949 557
                verify "$1/SpeedCam.xml" 313580345 1229
                verify "$1/SpeedCam.pba" 1040646221 2272
                verify "$1/SpeedCam_ALL_Images.zip" 1041030966 1006
                verify "$1/SpeedCam_ALL_Texts.zip" 3410567646 1448;;
            *) payload "$1";;
        esac''')
data['speedcam.sh'] = script.encode('ascii')
data['INSTALL-USB.md'] = (here/'INSTALL-0.3.0.md').read_bytes()
data['MANUAL-0.3.0.md'] = (here/'MANUAL-0.3.0.md').read_bytes()
for name in files.split():
    expected = f'{crc(data[name])} {len(data[name])} {name}'
    if expected not in data['MANUAL-0.3.0.md'].decode('utf8').splitlines():
        raise ValueError('Incorrect manual checksum: '+name)
data['LICENSE.md'] = (root/'LICENSE.md').read_bytes()
data['SHA256SUMS'] = ''.join(hashlib.sha256(b).hexdigest()+'  '+f+'\n'
                             for f,b in data.items()).encode('ascii')
out = root/'build/SpeedCam-0.3.0-USB.zip'
with zipfile.ZipFile(out, 'w') as archive:
    for name,b in data.items():
        archive.writestr(zipfile.ZipInfo(name, (2026,12,16,0,0,0)), b, zipfile.ZIP_DEFLATED)
print(out, hashlib.sha256(out.read_bytes()).hexdigest())
