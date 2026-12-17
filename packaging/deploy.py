"""SpeedCam 0.1.1 • run from the extracted distribution. Python 3.10+ and OpenSSH."""
import argparse
import hashlib
from pathlib import Path
import re
import secrets
import subprocess
import sys

HERE = Path(__file__).resolve().parent
FILES = ('libSpeedCam.so', 'SpeedCam.xml', 'SpeedCam.manifest',
         'SpeedCam_ALL_Images.zip', 'SpeedCam_ALL_Texts.zip')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['check', 'install', 'rollback', 'uninstall'])
    parser.add_argument('host', help='IPv4 or SSH config alias')
    parser.add_argument('--port', type=int, default=22)
    parser.add_argument('--token')
    args = parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._-]*', args.host) or not 1 <= args.port <= 65535:
        parser.error('Invalid host or port')
    if args.action == 'rollback':
        if not re.fullmatch('[a-f0-9]{16}', args.token or ''):
            parser.error('Supply --token from install')
    elif args.token:
        parser.error('--token only applies to rollback')
    token = args.token or secrets.token_hex(8)
    host = 'root@' + args.host
    port = str(args.port)
    ssh = ['ssh', '-T', '-p', port, host]
    checks = dict(line.split('  ', 1)[::-1] for line in
                  (HERE / 'SHA256SUMS').read_text('ascii').splitlines())
    for name in ['manage.sh'] + ['SpeedCam/' + f for f in FILES]:
        if hashlib.sha256((HERE / name).read_bytes()).hexdigest() != checks.get(name):
            sys.exit('Corrupted package: ' + name)
    script = (HERE / 'manage.sh').read_bytes()

    def run(action):
        subprocess.run(ssh + ['sh -s ' + action + ' ' + token], input=script, check=True)

    if args.action == 'install':
        run('check')
        stage = '/tmp/speedcam-' + token
        print('Rollback token:', token, flush=True)
        print('Temporary directory:', stage, flush=True)
        subprocess.run(ssh + ['umask 077 && mkdir ' + stage], check=True)
        subprocess.run(['scp', '-O', '-P', port, *FILES, host + ':' + stage + '/'],
                       cwd=HERE / 'SpeedCam', check=True)
    run(args.action)
    print('OK:', args.action)


if __name__ == '__main__':
    try:
        main()
    except (OSError, subprocess.CalledProcessError) as error:
        sys.exit('Deployment failed. Check output and actual NBT state before retrying. ' + str(error))
