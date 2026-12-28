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
    parser.add_argument('--empty', action='store_true', help='Control boot with no plugins')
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
    if args.empty:
        tree.mkdir('/plug', 0o40755)
    else:
        add_package(tree, args.package)
    args.output.touch(exist_ok=False)
    write(tree, str(args.output), args.shim.stat().st_size // 512)


def add_package(tree, package):
    for name in ('SpeedCam.xml', 'SpeedCam.manifest', 'libSpeedCam.so',
                 'SpeedCam_ALL_Texts.zip', 'SpeedCam_ALL_Images.zip'):
        data = (package / name).read_bytes()
        mode = 0o100755 if name.endswith('.so') else 0o100644
        tree.add('/plug/SpeedCam/' + name, mode, data, len(data))
    daemon = package / "nbt-speedcamsd"
    if daemon.exists():
        # Emulator tests may stage a test database/sound next to the plugin bundle;
        # a standalone production folder has them inside the bundle itself.
        db_path = package.parent / "cameras.txt"
        if not db_path.is_file():
            db_path = package / "cameras.txt"
        database = db_path.read_bytes()
        tree.add("/plug/SpeedCam/cameras.txt",0o100644,database,len(database))
        sound = package.parent / "bell.wav"
        if not sound.is_file():
            sound = package / "bell.wav"
        if sound.is_file():
            sound_blob = sound.read_bytes()
            tree.add("/plug/SpeedCam/bell.wav", 0o100644, sound_blob, len(sound_blob))
        blob = daemon.read_bytes()
        tree.add("/plug/SpeedCam/nbt-speedcamsd", 0o100755, blob, len(blob))
    resource = package / "SpeedCam.pba"
    if resource.is_file():
        blob = resource.read_bytes()
        tree.add("/plug/SpeedCam/SpeedCam.pba", 0o100644, blob, len(blob))
    module = package / "SpeedCamTile.so"
    if module.is_file():
        blob = module.read_bytes()
        tree.add("/plug/SpeedCam/SpeedCamTile.so", 0o100755, blob, len(blob))
    pref = package / "SpeedCam.position"
    if pref.is_file():
        blob = pref.read_bytes()
        tree.add("/plug/SpeedCam/SpeedCam.position", 0o100644, blob, len(blob))


if __name__ == '__main__':
    main()
