"""Create a NEW IDEmu QNX4 test shim. No changes to the input environment."""
import argparse
from pathlib import Path
import stat
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('idemu', type=Path, help='IDEmu installation folder')
    parser.add_argument('shim', type=Path, help='original F30 shim.img')
    parser.add_argument('package', type=Path, help='compiled SpeedCam directory')
    parser.add_argument('output', type=Path, help='new test shim.img')
    args = parser.parse_args()
    sys.path.insert(0, str(args.idemu.resolve()))
    from idemu.qnxfs.mkdisk import Tree, write
    from idemu.qnxfs.qnx4 import R
    src = R(str(args.shim))
    tree = Tree()
    for name, entry in src.walk():
        if name.startswith(('/.', '/plug')):
            continue
        if stat.S_ISDIR(entry['mode']):
            tree.mkdir(name, entry['mode'])
        elif stat.S_ISREG(entry['mode']):
            data = src.read(entry)
            tree.add(name, entry['mode'], data, len(data))
        else:
            parser.error('Unexpected file in test shim: ' + name)
    for name in ('SpeedCam.xml', 'SpeedCam.manifest', 'libSpeedCam.so',
                 'SpeedCam_ALL_Texts.zip', 'SpeedCam_ALL_Images.zip'):
        data = (args.package / name).read_bytes()
        mode = 0o100755 if name.endswith('.so') else 0o100644
        tree.add('/plug/SpeedCam/' + name, mode, data, len(data))
    args.output.touch(exist_ok=False)
    write(tree, str(args.output), args.shim.stat().st_size // 512)


if __name__ == '__main__':
    main()
