"""Build the SSH release or a flat USB distribution."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys
import zipfile
from deploy import FILES, HERE


def crc(b):
    table=[]
    for i in range(256):
        c=i<<24
        for _ in range(8):
            c=((c<<1) ^ (0x04c11db7 if c>>31 else 0)) & 0xffffffff
        table.append(c)
    c=0
    n=len(b)
    for x in b:
        c=((c<<8)&0xffffffff)^table[(c>>24)^x]
    while n:
        c=((c<<8)&0xffffffff)^table[(c>>24)^(n&255)]
        n >>= 8
    return c^0xffffffff


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--usb', action='store_true', help='Put plugin files and installer at USB root')
    usb = parser.parse_args().usb
    root = HERE.parent
    build = root / 'build'
    subprocess.run([sys.executable, '-B', root / 'tools/build/build.py'], check=True)
    items = {'SpeedCam/' + f: (build / 'SpeedCam' / f).read_bytes() for f in FILES}
    checks = '\n'.join(f'    verify "$1/{name}" {crc(data)} {len(data)}'
                       for name, data in zip(FILES, items.values()))
    script = (HERE / 'manage.sh.in').read_text('utf8').replace('@CHECKS@', checks)
    script = script.replace('@USB@', 'yes' if usb else 'no').encode()
    if usb:
        items = {Path(key).name: data for key, data in items.items()}
        items['speedcam.sh'] = script
        extra = ('INSTALL-USB.md', '../LICENSE.md')
    else:
        items['manage.sh'] = script
        extra = ('deploy.py', 'INSTALL.md', '../LICENSE.md')
    for name in extra:
        items[Path(name).name] = (HERE / name).read_bytes()
    items['SHA256SUMS'] = ''.join(hashlib.sha256(data).hexdigest() + '  ' + name + '\n'
                                  for name, data in items.items()).encode('ascii')
    out = build / ('SpeedCam-0.1.1-USB' if usb else 'SpeedCam-0.1.1-SSH')
    out.mkdir(exist_ok=True)
    with zipfile.ZipFile(Path(str(out) + '.zip'), 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in items.items():
            dest = out / name
            dest.parent.mkdir(exist_ok=True)
            dest.write_bytes(data)
            z.writestr(name if usb else out.name + '/' + name, data)
    print(out)


if __name__ == '__main__':
    main()
