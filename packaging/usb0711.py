"""Package only verified QNX binaries and companion resources for 0.7.11."""
from pathlib import Path
from zipfile import ZipFile, ZipInfo
import hashlib
import importlib.util
import sys
import zipfile

from package import crc

here = Path(__file__).resolve().parent
root = here.parent
bundle = root / 'build/SpeedCam'
if not bundle.is_dir():
    raise SystemExit('Build the production bundle first: python -B tools/build/build.py')

plugin_files = [
    'libSpeedCam.so',
    'SpeedCam.xml',
    'SpeedCam.manifest',
    'SpeedCam.pba',
    'SpeedCam_ALL_Images.zip',
    'SpeedCam_ALL_Texts.zip',
]
data = {}
for name in plugin_files:
    data['plugin/' + name] = (bundle / name).read_bytes()
data['nbt-speedcamsd'] = (bundle / 'nbt-speedcamsd').read_bytes()

# Verify that the exact production bundle requested by the plan is packaged.
pba = data['plugin/SpeedCam.pba']
if hashlib.sha256(pba).hexdigest() != 'dcbbd5110ed1bd62c3ba9c1ad71d4b8881c0fed8116640b49860720639743fcf':
    raise SystemExit('SpeedCam.pba does not match the verified production layout')
xml = data['plugin/SpeedCam.xml'].decode('utf-8')
if 'insertStateID="1"' not in xml or 'insertAfterFocusID="7599"' not in xml:
    raise SystemExit('SpeedCam.xml is not the patched production layout')
if any(x in xml for x in ('action="832"', 'action="833"', 'action="834"', 'action="841"')):
    raise SystemExit('SpeedCam.xml still contains removed test controls')
if '<hmiState id="51"' in xml or '<hmiState id="52"' in xml:
    raise SystemExit('SpeedCam.xml still contains removed test pages')
if b'ABI resolved' not in data['plugin/libSpeedCam.so']:
    raise SystemExit('libSpeedCam.so is not a production QNX build')
if b'/opt/speedcam/nbt-speedcamsd' not in data['plugin/libSpeedCam.so']:
    raise SystemExit('libSpeedCam.so has no daemon path')
if b'create version=0.7.11' not in data['plugin/libSpeedCam.so']:
    raise SystemExit('libSpeedCam.so is not version 0.7.11')
if b'/opt/speedcam/cameras.txt' not in data['nbt-speedcamsd']:
    raise SystemExit('nbt-speedcamsd has no database path')
if b'daemon 0.7.11' not in data['nbt-speedcamsd']:
    raise SystemExit('nbt-speedcamsd is not version 0.7.11')
if b'SOUND warning' not in data['nbt-speedcamsd']:
    raise SystemExit('nbt-speedcamsd has no warning playback path')

import xml.etree.ElementTree as ET
plugin = ET.fromstring(xml).find('pluginApp')
wide = {int(st.get('id')) for st in plugin.find('hmiStates')
        if any(int(p.get('id')) == 24 and p.get('value') == '3'
               for p in st.findall('./properties/property'))}
if wide != {10, 12, 13, 14, 15, 16, 17, 18, 50}:
    raise SystemExit(f'wide settings states are incomplete: {sorted(wide)}')

with ZipFile(__import__('io').BytesIO(data['plugin/SpeedCam_ALL_Images.zip'])) as images:
    names = set(images.namelist())
    for icon_id in [55001] + list(range(55030, 55038)) + [55040, 55041, 55042, 55043]:
        if f'{icon_id}.png' not in names:
            raise SystemExit(f'UI icon {icon_id}.png missing from SpeedCam_ALL_Images.zip')
    for kind, icon_id in ((1, 55020), (2, 55021), (3, 55022), (4, 55023), (5, 55024)):
        avatar = (root / 'assets/radarbase/avatars' / f'type-{kind}.png').read_bytes()
        if images.read(f'{icon_id}.png') != avatar:
            raise SystemExit(f'camera icon {icon_id}.png differs from RadarBase avatar')

with ZipFile(__import__('io').BytesIO(data['plugin/SpeedCam_ALL_Texts.zip'])) as texts:
    ru = texts.read('ru.txt').decode('utf-8')
    if '531=Стационарные' not in ru or '536=Мобильные / треноги' not in ru:
        raise SystemExit('menu texts are not the six-checkbox release')
    for stale in ('1170=Совместный тест', '1320=Тесты', '1330=Параметры теста',
                  '1340=Звук WAV', '1341=Проверка звука'):
        if stale in ru:
            raise SystemExit('menu texts still contain removed test strings: ' + stale)

spec = importlib.util.spec_from_file_location('speedcam_build', root / 'tools/build/build.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
bid = mod.build_id().encode()
if bid not in data['plugin/libSpeedCam.so'] or bid not in data['nbt-speedcamsd']:
    raise SystemExit('shared build ID is missing from the binaries')

# The 0.7.11 release keeps the verified 0.7.0 database (13.12.2026, 79714 points).
# It is in the verified 0.7.0 archive; fall back to the verified working copy.
db_source = None
old_zip = root / 'build/SpeedCam-0.7.0-USB.zip'
if old_zip.is_file():
    with ZipFile(old_zip) as z:
        db_source = z.read('SpeedCam-0.7.0/cameras.txt')
if db_source is None:
    candidate = root / 'build/_verify063/SpeedCam-0.6.3/cameras.txt'
    if candidate.is_file():
        db_source = candidate.read_bytes()
if db_source is None or len(db_source) != 2972395 or hashlib.sha256(db_source).hexdigest() != '37e14f891ec5f9ab16c01a78c38aa1f35de7828582c3b530e2fd6d809aa920ed' or b'590096,' not in db_source:
    raise SystemExit('verified 0.7.0 camera database is missing or changed')
data['cameras.txt'] = db_source

wav = (root / 'assets/sounds/bell.wav').read_bytes()
if len(wav) != 71618 or not wav.startswith(b'RIFF') or wav[8:12] != b'WAVE' or hashlib.sha256(wav).hexdigest() != '349dbdd6681633e814d69af0ce504e51dcc243e2fd673aaf45193ea2eb801bbf':
    raise SystemExit('bell.wav is missing or changed')
data['bell.wav'] = wav

checks = '\n'.join(f'{crc(b)} {len(b)} {Path(f).name}' for f, b in data.items())
manual = 'UPDATE-0.7.11.md'
data[manual] = (here / 'manual0711.in').read_text('utf8').replace('@CHECKS@', checks).encode()
(here / manual).write_bytes(data[manual])
data['DATABASE-NOTICE.md'] = (here / 'DATABASE-0711.md').read_bytes()
data['SOUND-NOTICE.md'] = (here / 'SOUND-NOTICE.md').read_bytes()
data['CC0-1.0.txt'] = (root / 'assets/sounds/CC0-1.0.txt').read_bytes()
data['LICENSE.md'] = (root / 'LICENSE.md').read_bytes()
data['SHA256SUMS'] = ''.join(hashlib.sha256(b).hexdigest() + '  ' + f + '\n' for f, b in data.items()).encode()
out = root / 'build/SpeedCam-0.7.11-USB.zip'
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for f, b in data.items():
        info = ZipInfo('SpeedCam-0.7.11/' + f, date_time=(2026, 12, 21, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, b)
print(out)
print('sha256', hashlib.sha256(out.read_bytes()).hexdigest())
