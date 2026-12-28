#!/usr/bin/env python3
"""Validate the Havanna Metallic application UI icon set and untouched camera assets."""
from pathlib import Path
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]
ICONS = ROOT / 'assets' / 'icons'
AVATARS = ROOT / 'assets' / 'radarbase' / 'avatars'

UI_ICONS = {
    55001: (63, 54),
    55030: (96, 96), 55031: (96, 96), 55032: (96, 96), 55033: (96, 96),
    55034: (96, 96), 55035: (96, 96), 55036: (96, 96), 55037: (96, 96),
    55040: (638, 452),
    55041: (64, 64),
    55042: (190, 49), 55043: (190, 49),
}


def decode_png(path):
    data = path.read_bytes()
    assert data[:8] == b'\x89PNG\r\n\x1a\n', path
    pos = 8
    width = height = color_type = bit_depth = None
    idat = bytearray()
    while pos < len(data):
        length = struct.unpack('>I', data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        crc = struct.unpack('>I', data[pos + 8 + length:pos + 12 + length])[0]
        assert crc == (zlib.crc32(kind + body) & 0xffffffff), (path, kind)
        pos += 12 + length
        if kind == b'IHDR':
            width, height, bit_depth, color_type, _, _, interlace = struct.unpack('>IIBBBBB', body)
            assert bit_depth == 8 and color_type == 6 and interlace == 0, (path, bit_depth, color_type, interlace)
        elif kind == b'IDAT':
            idat.extend(body)
        elif kind == b'IEND':
            break
    raw = zlib.decompress(bytes(idat))
    stride = width * 4
    bpp = 4
    rows = []
    prev = bytearray(stride)
    at = 0

    def paeth(a, b, c):
        p = a + b - c
        pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
        if pa <= pb and pa <= pc:
            return a
        return b if pb <= pc else c

    for _ in range(height):
        f = raw[at]
        at += 1
        cur = bytearray(raw[at:at + stride])
        at += stride
        if f == 1:
            for i in range(bpp, stride):
                cur[i] = (cur[i] + cur[i - bpp]) & 255
        elif f == 2:
            for i in range(stride):
                cur[i] = (cur[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride):
                left = cur[i - bpp] if i >= bpp else 0
                cur[i] = (cur[i] + ((left + prev[i]) >> 1)) & 255
        elif f == 4:
            for i in range(stride):
                left = cur[i - bpp] if i >= bpp else 0
                up = prev[i]
                up_left = prev[i - bpp] if i >= bpp else 0
                cur[i] = (cur[i] + paeth(left, up, up_left)) & 255
        elif f != 0:
            raise AssertionError((path, 'filter', f))
        rows.append(cur)
        prev = cur
    return width, height, rows


def pixel(rows, x, y):
    o = x * 4
    return rows[y][o], rows[y][o + 1], rows[y][o + 2], rows[y][o + 3]


def warm_pixels(rows):
    count = 0
    for row in rows:
        for x in range(0, len(row), 4):
            r, g, b, a = row[x], row[x + 1], row[x + 2], row[x + 3]
            if a > 128 and r >= g >= b and r - b >= 28 and r > 90:
                count += 1
    return count


def main():
    expected = ({55000} | set(UI_ICONS) | set(range(55002, 55015)) | set(range(55020, 55025)) |
                set(range(55044, 55051)))
    actual = {int(p.stem) for p in ICONS.glob('*.png')}
    assert actual == expected, 'unexpected icon set: %s' % sorted(actual ^ expected)

    # Original camera icons must remain exact RadarBase avatars.
    for kind, icon_id in ((1, 55020), (2, 55021), (3, 55022), (4, 55023), (5, 55024)):
        avatar = AVATARS / ('type-%d.png' % kind)
        assert (ICONS / ('%d.png' % icon_id)).read_bytes() == avatar.read_bytes(), icon_id
    # New hazard icons: official RadarBase avatars or generated RadarBase-style sources.
    CUSTOM = ROOT / 'assets' / 'radarbase' / 'custom'
    for icon_id, source in (
            (55044, AVATARS / 'type-7.png'), (55045, CUSTOM / 'kind-200.png'),
            (55046, AVATARS / 'type-64.png'), (55047, AVATARS / 'type-62.png'),
            (55048, CUSTOM / 'kind-201.png'), (55049, CUSTOM / 'kind-202.png'),
            (55050, AVATARS / 'type-0.png')):
        assert source.exists(), source
        assert (ICONS / ('%d.png' % icon_id)).read_bytes() == source.read_bytes(), icon_id
        w, h, rows = decode_png(ICONS / ('%d.png' % icon_id))
        assert (w, h) == (90, 90), (icon_id, w, h)
        assert pixel(rows, 0, 0)[3] == 0 and pixel(rows, 45, 45)[3] == 255, icon_id
    # Speed-limit signs are unchanged 96x96 resources.
    for icon_id in range(55002, 55015):
        w, h, _ = decode_png(ICONS / ('%d.png' % icon_id))
        assert (w, h) == (96, 96), icon_id

    warm_min = {
        55001: 250,
        55030: 400, 55031: 400, 55032: 400, 55033: 400,
        55034: 400, 55035: 700, 55036: 400, 55037: 400,
        55040: 1500, 55041: 120, 55042: 250, 55043: 250,
    }
    for icon_id, size in UI_ICONS.items():
        w, h, rows = decode_png(ICONS / ('%d.png' % icon_id))
        assert (w, h) == size, (icon_id, w, h, size)
        # Transparent corners prove these are icon assets, not flat squares.
        for x, y in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
            assert pixel(rows, x, y)[3] == 0, (icon_id, 'corner', x, y)
        warm = warm_pixels(rows)
        assert warm >= warm_min[icon_id], (icon_id, 'Havanna accent pixels', warm, warm_min[icon_id])
        if icon_id == 55040:
            assert pixel(rows, 319, 200)[3] == 255, 'radar field interior must be opaque'
            assert pixel(rows, 0, 451)[3] == 0, 'radar field outside semicircle must be transparent'
        if icon_id == 55041:
            assert pixel(rows, 32, 32)[3] == 0, 'selection ring centre must stay transparent for the camera marker'
        if icon_id in (55042, 55043):
            assert pixel(rows, 95, 24)[3] > 200, 'caption plaque centre must be opaque'
        if icon_id == 55042:
            assert pixel(rows, 2, 24)[3] == 0, 'single caption horizontal margin must stay transparent'
    print('icon check OK: %d UI icons, 12 camera/hazard icons' % len(UI_ICONS))


if __name__ == '__main__':
    main()
