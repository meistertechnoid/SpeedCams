"""Regenerate the traced "60" outlines for the 6WB speed-limit sign (kind 200).

Uses BMWTARG.ttf (BMWTA_RG) from the QNX NBT system fonts (in the IDEmu image:
/ro/common/font/BMWTARG.ttf, at runtime /opt/hmi/ID5/data/ro/common/font/).
The regular-weight glyphs are synthetically emboldened by 1.5 px (at the final
icon scale), rasterized with 16x supersampling and traced to integer polygon
data in tools/build/sign_digits_60.py; make_cluster_icons.py then builds the
firmware header without Pillow.

Usage:
  python tools/build/make_sign_digits.py [--check] [--font PATH]
"""
from pathlib import Path
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:  # pragma: no cover - regeneration only
    sys.exit('Pillow is required to regenerate tools/build/sign_digits_60.py')

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import make_cluster_icons as icons  # noqa: E402

FONT_NAME = 'BMWTARG.ttf (BMWTA_RG)'
FONT_CANDIDATES = (
    ROOT / 'build' / 'BMWTARG.ttf',
    Path('/opt/hmi/ID5/data/ro/common/font/BMWTARG.ttf'),
    Path('/ro/common/font/BMWTARG.ttf'),
)
TEXT = '60'
TARGET_W, TARGET_H = 78.0, 56.0
STROKE_PX = 1.5
SUPERSAMPLE = 16
TOLERANCE = 0.04
OUT = HERE / 'sign_digits_60.py'


def find_font(explicit=None):
    if explicit is not None:
        path = Path(explicit)
        if path.is_file():
            return path
        raise FileNotFoundError('BMWTARG.ttf not found at %s' % path)
    for path in FONT_CANDIDATES:
        if path.is_file():
            return path
    raise FileNotFoundError('BMWTARG.ttf not found; pass --font PATH or put it in build/BMWTARG.ttf')


def load_font(path, pixel_height):
    probe = ImageFont.truetype(str(path), 400)
    bb = probe.getbbox(TEXT)
    size = int(round(400 * pixel_height / (bb[3] - bb[1])))
    return ImageFont.truetype(str(path), size)


def remove_collinear(points):
    changed = True
    while changed and len(points) >= 3:
        changed = False
        kept = []
        n = len(points)
        for i in range(n):
            a, b, c = points[i - 1], points[i], points[(i + 1) % n]
            cross = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
            if cross == 0 and (b[0] - a[0]) * (c[0] - b[0]) + (b[1] - a[1]) * (c[1] - b[1]) >= 0:
                changed = True
                continue
            kept.append(b)
        points = kept
    return points


def trace_glyphs(font_path):
    glyph_height = (TARGET_H - 2.0 * STROKE_PX) * SUPERSAMPLE
    font = load_font(font_path, glyph_height)
    bb = font.getbbox(TEXT)
    w, h = bb[2] - bb[0], bb[3] - bb[1]
    pad = SUPERSAMPLE * 4
    mask = Image.new('L', (w + 2 * pad, h + 2 * pad), 0)
    ImageDraw.Draw(mask).text(
        (pad - bb[0], pad - bb[1]), TEXT, font=font, fill=255,
        stroke_width=int(round(STROKE_PX * SUPERSAMPLE)), stroke_fill=255)
    width, height = mask.size
    px = mask.load()
    cells = [(x, y) for y in range(height) for x in range(width) if px[x, y] >= 128]
    loops = icons.marching_loops(cells)

    xs = [p[0] for pts, _, _ in loops for p in pts]
    ys = [p[1] for pts, _, _ in loops for p in pts]
    minx, maxx, miny, maxy = min(xs), max(xs), min(ys), max(ys)
    scale = min(TARGET_W / (maxx - minx), TARGET_H / (maxy - miny))
    sx = sy = scale
    ox = 64.0 - (maxx - minx) * sx * 0.5 - minx * sx
    oy = 64.0 - (maxy - miny) * sy * 0.5 - miny * sy

    outers, holes = [], []
    for pts, outer, area2 in loops:
        if abs(area2) < 500:
            continue
        scaled = [(ox + x * sx, oy + y * sy) for x, y in pts]
        simplified = icons.simplify_closed(scaled, TOLERANCE)
        q = []
        for x, y in simplified:
            p = (int(round(x)), int(round(y)))
            if not q or q[-1] != p:
                q.append(p)
        if len(q) > 1 and q[0] == q[-1]:
            q.pop()
        q = remove_collinear(q)
        if len(q) < 3:
            continue
        item = (q, abs(icons.polygon_area2(q)) * 0.5)
        (outers if outer else holes).append(item)
    outers.sort(key=lambda item: (-item[1], item[0][0]))
    holes.sort(key=lambda item: (-item[1], item[0][0]))
    if len(outers) != 2 or len(holes) != 2:
        raise ValueError('expected two digit outers and two counters, got %d/%d'
                         % (len(outers), len(holes)))
    for pts, _ in outers + holes:
        if len(pts) > 99:
            raise ValueError('glyph polygon with %d points exceeds 99' % len(pts))
    return [pts for pts, _ in outers], [pts for pts, _ in holes]


def fmt_poly(points):
    lines = []
    cur = '    ['
    for x, y in points:
        piece = '(%d, %d), ' % (x, y)
        if len(cur) + len(piece) > 96:
            lines.append(cur.rstrip())
            cur = '     '
        cur += piece
    lines.append(cur.rstrip())
    lines.append('    ],')
    return '\n'.join(lines)


def render_source(outers, holes):
    all_pts = [p for poly in outers + holes for p in poly]
    bbox = (min(x for x, _ in all_pts), min(y for _, y in all_pts),
            max(x for x, _ in all_pts), max(y for _, y in all_pts))
    lines = [
        '"""Vector outlines of the digits "60" for the 6WB speed-limit icon (kind 200).',
        '',
        'Generated by tools/build/make_sign_digits.py from BMWTARG.ttf (BMWTA_RG),',
        'the QNX NBT system font at /opt/hmi/ID5/data/ro/common/font/BMWTARG.ttf.',
        'The regular-weight glyphs get a synthetic 1.5 px emboldening, are',
        'rasterized at 16x supersampling and traced to integer polygons in the',
        '128x128 icon design box, centred on (64, 64). The pair fits the 78x56 px',
        'envelope inside the r=50 black inner field of the sign. Pillow is needed',
        'only to regenerate this file; the icon generator imports these contours',
        'as pure data.',
        '"""',
        '',
        "FONT = '%s'" % FONT_NAME,
        "TEXT = '60'",
        'BBOX = (%d, %d, %d, %d)' % bbox,
        'OUTERS = [',
    ]
    lines.extend(fmt_poly(p) for p in outers)
    lines.append(']')
    lines.append('HOLES = [')
    lines.extend(fmt_poly(p) for p in holes)
    lines.append(']')
    return '\n'.join(lines) + '\n'


def main():
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='verify sign_digits_60.py is current')
    parser.add_argument('--font', type=Path, default=None, help='path to BMWTARG.ttf')
    args = parser.parse_args()
    outers, holes = trace_glyphs(find_font(args.font))
    source = render_source(outers, holes)
    if args.check:
        current = OUT.read_text('utf8') if OUT.is_file() else ''
        if current != source:
            sys.exit('%s is out of date' % OUT)
        print('%s OK (%d outer, %d hole polygons)' % (OUT.name, len(outers), len(holes)))
        return
    OUT.write_text(source, encoding='utf8')
    print('wrote %s (%d outer, %d hole polygons)' % (OUT, len(outers), len(holes)))


if __name__ == '__main__':
    main()
