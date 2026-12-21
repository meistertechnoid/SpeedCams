"""Render actual overlay ARGB frames from test_pill over a dark CID backdrop.

Pure Python (no Pillow) so host previews stay reproducible on any machine.
"""
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'build'
OUT = ROOT / 'docs' / 'design'
WIDTH, HEIGHT = 1280, 480

FRAMES = [
    ('layout-normal.argb', '0.7.1-overlay-normal.png'),
    ('layout-warn.argb', '0.7.1-overlay-overspeed.png'),
    ('layout-bottom.argb', '0.7.1-overlay-bottom.png'),
    ('layout-small.argb', '0.7.1-overlay-small.png'),
    ('layout-large.argb', '0.7.1-overlay-large.png'),
    ('layout-nolimit.argb', '0.7.1-overlay-nolimit.png'),
]


def png_chunk(kind, data):
    return (struct.pack('>I', len(data)) + kind + data +
            struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff))


def composite(frame_path, out_path):
    raw = frame_path.read_bytes()
    if len(raw) != WIDTH * HEIGHT * 4:
        raise ValueError(f'{frame_path}: unexpected size {len(raw)}')
    rows = []
    for y in range(HEIGHT):
        # Subtle dark gradient like the head-unit CID backdrop.
        t = y / float(HEIGHT - 1)
        bg_r = int(16 - 8 * t)
        bg_g = int(21 - 10 * t)
        bg_b = int(28 - 12 * t)
        row = bytearray([0])
        for x in range(WIDTH):
            v = struct.unpack_from('<I', raw, (y * WIDTH + x) * 4)[0]
            a = (v >> 24) & 255
            r = (v >> 16) & 255
            g = (v >> 8) & 255
            b = v & 255
            if a == 255:
                row.extend((r, g, b, 255))
            elif a == 0:
                row.extend((bg_r, bg_g, bg_b, 255))
            else:
                row.extend(((r * a + bg_r * (255 - a)) // 255,
                            (g * a + bg_g * (255 - a)) // 255,
                            (b * a + bg_b * (255 - a)) // 255, 255))
        rows.append(bytes(row))
    png = (b'\x89PNG\r\n\x1a\n' +
           png_chunk(b'IHDR', struct.pack('>IIBBBBB', WIDTH, HEIGHT, 8, 6, 0, 0, 0)) +
           png_chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) +
           png_chunk(b'IEND', b''))
    out_path.write_bytes(png)
    return out_path


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    missing = [name for name, _ in FRAMES if not (SRC / name).is_file()]
    if missing:
        print('Run tests/run_all.py first; missing: ' + ', '.join(missing), file=sys.stderr)
        return 1
    for src, dst in FRAMES:
        print(composite(SRC / src, OUT / dst))
    return 0


if __name__ == '__main__':
    sys.exit(main())
