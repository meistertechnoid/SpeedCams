"""Package only verified QNX binaries and their companion resources for 0.6.3."""
from pathlib import Path
import json, hashlib, zipfile, sys
from package import crc

if not __debug__ or len(sys.argv)!=6:
    raise SystemExit('usb063.py NATIVE_RUN ROUTE_RUN BASELINE_RUN DATABASE ROAD_RUN')
here=Path(__file__).resolve().parent
root=here.parent
dest=root/'docs/usb-0.6.3'
dest.mkdir(exist_ok=True)
for name,run in zip(('native','route','baseline'),sys.argv[1:4],strict=True):
    path=root/'build'/run
    report=json.loads((path/'report.json').read_text('utf8'))
    assert report['checks'] and all(report['checks'].values()),name
    if name!='baseline':
        log=(path/'events.txt').read_bytes()
        assert b'daemon 0.6.3' in log and b'path=/opt/speedcam/cameras.txt' in log
        (dest/(name+'.log')).write_bytes(log)
    if name=='native':
        assert report['checks']['most'] and report['checks']['validator']
        assert all(report['checks'][k] for k in ('cds','allowed','no_state_gate','cds_park_no_gps'))
        assert b'test=1 result=allowed gear=3 source=CDS' in log
        assert b'test=1 result=speed' not in log
        bundle=report['bundle']
        data={('plugin/' if f!='nbt-speedcamsd' else '')+f:(path/'SpeedCam'/f).read_bytes() for f in bundle}
        assert len(data)==7 and all(hashlib.sha256(b).hexdigest()==bundle[Path(f).name] for f,b in data.items())
        assert b'/opt/speedcam/nbt-speedcamsd' in data['plugin/libSpeedCam.so']
        assert b'/opt/speedcam/cameras.txt' in data['nbt-speedcamsd']
        assert b'CDS driving.gear subscribed' in log
        data['cameras.txt']=Path(sys.argv[4]).read_bytes()
        assert b'590096,' in data['cameras.txt'] and b'DB count=74096 error=0' in log
        assert hashlib.sha256(data['cameras.txt']).hexdigest()==report['database_sha256']
    if name=='route': assert report['checks']['joint']
    (dest/(name+'.json')).write_bytes((path/'report.json').read_bytes())
road=root/'build'/sys.argv[5]
gps=json.loads((road/'report.json').read_text('utf8'))
assert gps['checks'] and all(gps['checks'].values())
assert gps['bundle']==bundle and gps['database_sha256']==hashlib.sha256(data['cameras.txt']).hexdigest()
assert b'match id=590096 limit=60' in (road/'events.txt').read_bytes()
(dest/'road.json').write_bytes((road/'report.json').read_bytes())
checks='\n'.join(f'{crc(b)} {len(b)} {Path(f).name}' for f,b in data.items())
manual='UPDATE-0.6.3.md'
data[manual]=(here/'manual063.in').read_text('utf8').replace('@CHECKS@',checks).encode()
(here/manual).write_bytes(data[manual])
data['DATABASE-NOTICE.md']=(here/'DATABASE-063.md').read_bytes()
data['LICENSE.md']=(root/'LICENSE.md').read_bytes()
data['SHA256SUMS']=''.join(hashlib.sha256(b).hexdigest()+'  '+f+'\n' for f,b in data.items()).encode()
out=root/'build/SpeedCam-0.6.3-USB.zip'
with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as z:
    for f,b in data.items(): z.writestr('SpeedCam-0.6.3/'+f,b)
print(out,hashlib.sha256(out.read_bytes()).hexdigest())
