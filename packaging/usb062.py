"""Package only verified QNX binaries and their companion resources for 0.6.2."""
from pathlib import Path
import json, hashlib, zipfile, sys
from package import crc

here=Path(__file__).resolve().parent
root=here.parent
dest=root/'docs/usb-0.6.2'
dest.mkdir(exist_ok=True)
for name,run in zip(('native','route','baseline'),sys.argv[1:],strict=True):
    path=root/'build'/run
    report=json.loads((path/'report.json').read_text('utf8'))
    assert report['checks'] and all(report['checks'].values()),name
    if name!='baseline':
        log=(path/'events.txt').read_bytes()
        assert b'daemon 0.6.2' in log and b'path=/opt/speedcam/cameras.txt' in log
        (dest/(name+'.log')).write_bytes(log)
    if name=='native':
        assert report['checks']['most'] and report['checks']['validator']
        bundle=report['bundle']
        data={('plugin/' if f!='nbt-speedcamsd' else '')+f:(path/'SpeedCam'/f).read_bytes() for f in bundle}
        assert len(data)==7 and all(hashlib.sha256(b).hexdigest()==bundle[Path(f).name] for f,b in data.items())
        assert b'/opt/speedcam/nbt-speedcamsd' in data['plugin/libSpeedCam.so']
        assert b'/opt/speedcam/cameras.txt' in data['nbt-speedcamsd']
        data['cameras.txt']=(root/'assets/database/cameras.txt').read_bytes()
        assert hashlib.sha256(data['cameras.txt']).hexdigest()==report['database_sha256']
    if name=='route': assert report['checks']['joint']
    (dest/(name+'.json')).write_bytes((path/'report.json').read_bytes())
checks='\n'.join(f'{crc(b)} {len(b)} {Path(f).name}' for f,b in data.items())
manual='UPDATE-0.6.2.md'
data[manual]=(here/'manual062.in').read_text('utf8').replace('@CHECKS@',checks).encode()
(here/manual).write_bytes(data[manual])
data['DATABASE-NOTICE.md']=(here/'DATABASE-NOTICE.md').read_bytes()
data['LICENSE.md']=(root/'LICENSE.md').read_bytes()
data['SHA256SUMS']=''.join(hashlib.sha256(b).hexdigest()+'  '+f+'\n' for f,b in data.items()).encode()
out=root/'build/SpeedCam-0.6.2-USB.zip'
with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as z:
    for f,b in data.items(): z.writestr('SpeedCam-0.6.2/'+f,b)
print(out,hashlib.sha256(out.read_bytes()).hexdigest())
