#!/usr/bin/env python3
"""Regression check for SpeedCam paths (host-only, no QNX).

Runtime daemon and built-in database paths must be /opt/speedcam; settings,
display and the user-managed USB database stay in /var/opt/SpeedCam. Old daemon
paths are allowed only in prose, migration checks, rollback and archived
instructions.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DAEMON = '/opt/speedcam/nbt-speedcamsd'
DATABASE = '/opt/speedcam/cameras.txt'
OLD_DAEMON = '/var/opt/SpeedCam/nbt-speedcamsd'
OLD_DATABASE = '/var/opt/SpeedCam/cameras.txt'
OLD_UPPER = '/opt/SpeedCam'


def has_old_upper(text):
    # Do not match the /opt/SpeedCam suffix inside /var/opt/SpeedCam.
    return re.search(r'(?<![A-Za-z0-9_])/opt/SpeedCam(?:/|\b)', text) is not None


def read(path):
    return (ROOT / path).read_text('utf8')


def check_runtime_files():
    checks = [
        ('rhmiapp/gps_client.hpp', DAEMON),
        ('daemon/main.cpp', DATABASE),
    ]
    for name, required in checks:
        text = read(name)
        assert required in text, f'{name}: missing {required}'
        for bad in (OLD_DAEMON, OLD_DATABASE):
            assert bad not in text, f'{name}: obsolete path {bad}'
        assert not has_old_upper(text), f'{name}: obsolete case-sensitive path {OLD_UPPER}'

    camera_db = read('daemon/cameras/camera_database.cpp')
    assert DATABASE in camera_db and OLD_DATABASE in camera_db, 'camera_database.cpp paths changed'

    for name in ('tools/emulator/seventh.py', 'tools/emulator/gps_scenario.py'):
        text = read(name)
        assert '/opt/speedcam' in text, f'{name}: missing /opt/speedcam install path'
        assert OLD_DAEMON not in text, f'{name}: obsolete daemon path {OLD_DAEMON}'
        # The built-in database is /opt/speedcam/cameras.txt; the user import path
        # /var/opt/SpeedCam/cameras.txt is intentional since 0.7.12.
        assert DATABASE in text or name.endswith('gps_scenario.py'), f'{name}: built-in database path missing'
        # The USB logger test intentionally uses /var/opt/SpeedCam/umassTest.
        for line_no, line in enumerate(text.splitlines(), 1):
            if has_old_upper(line):
                raise AssertionError(f'{name}:{line_no}: case-sensitive old path {OLD_UPPER}')

    prefs = read('rhmiapp/preferences.hpp')
    display = read('rhmiapp/display.hpp')
    assert '/var/opt/SpeedCam/options' in prefs
    assert '/var/opt/SpeedCam/display' in display
    assert DAEMON not in prefs + display and DATABASE not in prefs + display


def shell_blocks(text):
    blocks = []
    for m in re.finditer(r'~~~sh\n(.*?)~~~', text, re.S):
        blocks.append(m.group(1))
    return blocks


def expand_shell_vars(line, variables):
    def repl(m):
        return variables.get(m.group(1), m.group(0))
    previous = None
    out = line
    while out != previous:
        previous = out
        out = re.sub(r'\$\{?([A-Za-z_][A-Za-z0-9_]*)\}?', repl, out)
    return out


def check_manual(path, version):
    text = read(path)
    blocks = shell_blocks(text)
    assert blocks, f'{path}: no shell blocks'
    variables = {}
    for block in blocks:
        for raw in block.splitlines():
            line = raw.strip()
            if not line or line.startswith('#'):
                continue
            assign = re.match(r'^([A-Za-z_][A-Za-z0-9_]*)=(.*)$', line)
            if assign:
                variables[assign.group(1)] = assign.group(2).strip('"\'')
            expanded = expand_shell_vars(line, variables)
            # Migration check of an unrelated old directory is explicitly allowed.
            if line.startswith('ls -ld ') and has_old_upper(expanded):
                continue
            assert OLD_DAEMON not in expanded, f'{path}: obsolete daemon path in command: {line}'
            assert OLD_DATABASE not in expanded, f'{path}: obsolete database path in command: {line}'
            assert not has_old_upper(expanded), f'{path}: obsolete case-sensitive path in command: {line}'
    # The install directory variable must point to the lowercase daemon directory.
    assert re.search(r'^D=/opt/speedcam\s*$', text, re.M), f'{path}: D=/opt/speedcam missing'
    assert f'U=/mnt/umass00100t7/SpeedCam-{version}' in text, f'{path}: USB path/version mismatch'
    assert f'version={version}' in text, f'{path}: expected version={version} missing'
    joined = ' '.join(shell_blocks(text))
    assert OLD_DAEMON not in joined, f'{path}: obsolete daemon path in shell block'
    assert OLD_DATABASE not in joined, f'{path}: obsolete database path in shell block'


def check_packager(path, version):
    text = read(path)
    assert f"SpeedCam-{version}" in text, f'{path}: version {version} missing'
    assert '/opt/speedcam/nbt-speedcamsd' in text, f'{path}: daemon path assertion missing'
    assert '/opt/speedcam/cameras.txt' in text, f'{path}: database path assertion missing'
    for bad in (OLD_DAEMON, OLD_DATABASE):
        assert bad not in text, f'{path}: obsolete path {bad}'


def main():
    check_runtime_files()
    # 0.6.1, 0.6.2 and current 0.7.13 instructions and packagers.
    for version in ('0.6.1', '0.6.2', '0.7.11', '0.7.12', '0.7.13', '0.7.14', '0.7.15'):
        manual = ROOT / f'packaging/manual{version.replace(".", "")}.in'
        update = ROOT / f'packaging/UPDATE-{version}.md'
        usb = ROOT / f'packaging/usb{version.replace(".", "")}.py'
        if manual.exists():
            check_manual(str(manual.relative_to(ROOT)), version)
        if update.exists():
            check_manual(str(update.relative_to(ROOT)), version)
        if usb.exists():
            check_packager(str(usb.relative_to(ROOT)), version)
    assert (ROOT / 'packaging/usb061.py').exists()
    print('check_paths OK')


if __name__ == '__main__':
    sys.exit(main())
