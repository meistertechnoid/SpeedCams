"""Package only verified QNX binaries and companion resources for 0.7.14."""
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
root_files = ['nbt-speedcamsd', 'cameras.txt', 'bell.wav']
data = {}
for name in plugin_files:
    data['plugin/' + name] = (bundle / name).read_bytes()
for name in root_files:
    if name == 'cameras.txt':
        data[name] = None  # filled after database verification below
    elif name == 'bell.wav':
        data[name] = None  # filled after sound verification below
    else:
        data[name] = (bundle / name).read_bytes()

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
if b'create version=0.7.14' not in data['plugin/libSpeedCam.so']:
    raise SystemExit('libSpeedCam.so is not version 0.7.14')
if b'/opt/speedcam/cameras.txt' not in data['nbt-speedcamsd']:
    raise SystemExit('nbt-speedcamsd has no database path')
if b'daemon 0.7.14' not in data['nbt-speedcamsd']:
    raise SystemExit('nbt-speedcamsd is not version 0.7.14')
if b'SOUND warning' not in data['nbt-speedcamsd']:
    raise SystemExit('nbt-speedcamsd has no warning playback path')
if b'DB import' not in data['nbt-speedcamsd']:
    raise SystemExit('nbt-speedcamsd has no database import diagnostics')

import xml.etree.ElementTree as ET
plugin = ET.fromstring(xml).find('pluginApp')
wide = {int(st.get('id')) for st in plugin.find('hmiStates')
        if any(int(p.get('id')) == 24 and p.get('value') == '3'
               for p in st.findall('./properties/property'))}
if wide != {10, 12, 13, 14, 15, 16, 17, 18, 50}:
    raise SystemExit(f'wide settings states are incomplete: {sorted(wide)}')
action_ids = {int(a.get('id')) for a in plugin.find('actions')}
if not set(range(1442, 1449)).issubset(action_ids):
    raise SystemExit('new hazard filter actions are missing from SpeedCam.xml')

with ZipFile(__import__('io').BytesIO(data['plugin/SpeedCam_ALL_Images.zip'])) as images:
    names = set(images.namelist())
    for icon_id in [55001] + list(range(55030, 55038)) + [55040, 55041, 55042, 55043] + list(range(55044, 55051)):
        if f'{icon_id}.png' not in names:
            raise SystemExit(f'UI icon {icon_id}.png missing from SpeedCam_ALL_Images.zip')
    for kind, icon_id in ((1, 55020), (2, 55021), (3, 55022), (4, 55023), (5, 55024)):
        avatar = (root / 'assets/radarbase/avatars' / f'type-{kind}.png').read_bytes()
        if images.read(f'{icon_id}.png') != avatar:
            raise SystemExit(f'camera icon {icon_id}.png differs from RadarBase avatar')
    official = root / 'assets/radarbase/avatars'
    custom = root / 'assets/radarbase/custom'
    for icon_id, source in (
            (55044, official / 'type-7.png'), (55045, custom / 'kind-200.png'),
            (55046, official / 'type-64.png'), (55047, official / 'type-62.png'),
            (55048, custom / 'kind-201.png'), (55049, custom / 'kind-202.png'),
            (55050, official / 'type-0.png')):
        if images.read(f'{icon_id}.png') != source.read_bytes():
            raise SystemExit(f'hazard icon {icon_id}.png differs from source {source.name}')

with ZipFile(__import__('io').BytesIO(data['plugin/SpeedCam_ALL_Texts.zip'])) as texts:
    ru = texts.read('ru.txt').decode('utf-8')
    if ('531=Стационарные' not in ru or '536=Мобильные / треноги' not in ru or
            '1362=Пешеходные переходы' not in ru or '1368=Прочие опасности' not in ru):
        raise SystemExit('menu texts are not the current filter release')
    for text in ('1344=Вернуть встроенную базу', '1345=Загрузить с USB', '1346=Удалить базу'):
        if text not in ru:
            raise SystemExit('database menu text missing: ' + text)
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

# 0.7.14 packages the verified OpenSpeedcam export of 21.12.2026 16:50.
db_source = (root / 'assets/database/cameras.txt').read_bytes()
if (len(db_source) != 7911740 or
        hashlib.sha256(db_source).hexdigest() != '65a323efbaeef9d0789901fe04814d10912b026b5accf602bbc2ba1d7bd8649a' or
        not db_source.startswith(b'IDX,X,Y,TYPE,SPEED,DIRTYPE,DIRECTION // OpenSpeedcam 21-12-2026 16:50') or
        b'590096,' not in db_source):
    raise SystemExit('verified 21.12.2026 OpenSpeedcam database is missing or changed')
data['cameras.txt'] = db_source

wav = (root / 'assets/sounds/bell.wav').read_bytes()
if len(wav) != 71618 or not wav.startswith(b'RIFF') or wav[8:12] != b'WAVE' or hashlib.sha256(wav).hexdigest() != '349dbdd6681633e814d69af0ce504e51dcc243e2fd673aaf45193ea2eb801bbf':
    raise SystemExit('bell.wav is missing or changed')
data['bell.wav'] = wav

tree_lines = []
installed_lines = []
for name in plugin_files:
    blob = data['plugin/' + name]
    tree_lines.append(f'    verify "$base/plugin/{name}" {crc(blob)} {len(blob)}')
    installed_lines.append(f'    verify "$P/{name}" {crc(blob)} {len(blob)}')
for name in root_files:
    blob = data[name]
    tree_lines.append(f'    verify "$base/{name}" {crc(blob)} {len(blob)}')
    installed_lines.append(f'    verify "$D/{name}" {crc(blob)} {len(blob)}')
script = (here / 'speedcam-install.sh.in').read_text('utf8')
script = script.replace('@VERSION@', '0.7.14').replace('@BACKUP@', 'upgrade-0714')
script = script.replace('@CHECKS_TREE@', '\n'.join(tree_lines))
script = script.replace('@CHECKS_INSTALLED@', '\n'.join(installed_lines))
data['speedcam-install.sh'] = script.encode()

data['DATABASE-NOTICE.md'] = (here / 'DATABASE-0714.md').read_bytes()
data['SOUND-NOTICE.md'] = (here / 'SOUND-NOTICE.md').read_bytes()
data['CC0-1.0.txt'] = (root / 'assets/sounds/CC0-1.0.txt').read_bytes()
data['LICENSE.md'] = (root / 'LICENSE.md').read_bytes()
checks = '\n'.join(f'{crc(b)} {len(b)} {Path(f).name}' for f, b in data.items())
manual = 'UPDATE-0.7.14.md'
data[manual] = (here / 'manual0714.in').read_text('utf8').replace('@CHECKS@', checks).encode()
(here / manual).write_bytes(data[manual])
# Update SHA256SUMS to include the bundled installer script and manual as well.
data['SHA256SUMS'] = ''.join(hashlib.sha256(b).hexdigest() + '  ' + f + '\n' for f, b in data.items()).encode()
out = root / 'build/SpeedCam-0.7.14-USB.zip'
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for f, b in data.items():
        info = ZipInfo('SpeedCam-0.7.14/' + f, date_time=(2026, 12, 23, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, b)
print(out)
print('sha256', hashlib.sha256(out.read_bytes()).hexdigest())
