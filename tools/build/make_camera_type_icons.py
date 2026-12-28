"""Generate custom RadarBase-style camera icons for coarse OpenSpeedcam kinds.

The three generated sources use the same 90x90 rounded red frame / white field
as the official RadarBase warning avatars; only the central glyph differs.
They live in assets/radarbase/custom and are copied to RHMI assets by
tools/build/make_icons.py. Official RadarBase avatars for kinds 7, 62, 64 and
0 are stored in assets/radarbase/avatars.
"""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]
AVATARS = ROOT / 'assets' / 'radarbase' / 'avatars'
OUT = ROOT / 'assets' / 'radarbase' / 'custom'
BASE = AVATARS / 'type-0.png'
DARK = (33, 34, 39, 255)
RED = (213, 61, 47, 255)
S = 4


def font_path():
    for name in ('arialbd.ttf', 'segoeuib.ttf', 'DejaVuSans-Bold.ttf'):
        for folder in (Path(r'C:\Windows\Fonts'), Path('/usr/share/fonts/truetype/dejavu')):
            p = folder / name
            if p.exists():
                return str(p)
    return None


def blank():
    im = Image.open(BASE).convert('RGBA')
    ImageDraw.Draw(im).rectangle([7, 7, 82, 82], fill=(255, 255, 255, 255))
    return im


def layer():
    return Image.new('RGBA', (90 * S, 90 * S), (0, 0, 0, 0))


def finish(base, glyph):
    small = glyph.resize((90, 90), Image.LANCZOS)
    out = base.copy()
    out.alpha_composite(small)
    return out


def bezier(points, steps=100):
    out = []
    for i in range(steps + 1):
        t = i / steps
        x = ((1 - t) ** 3) * points[0][0] + 3 * ((1 - t) ** 2) * t * points[1][0] + 3 * (1 - t) * t * t * points[2][0] + (t ** 3) * points[3][0]
        y = ((1 - t) ** 3) * points[0][1] + 3 * ((1 - t) ** 2) * t * points[1][1] + 3 * (1 - t) * t * t * points[2][1] + (t ** 3) * points[3][1]
        out.append((x * S, y * S))
    return out


def dot(draw, x, y, r, colour):
    draw.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=colour)


def road_sign():
    im = blank()
    g = layer()
    d = ImageDraw.Draw(g)
    cx, cy, r = 45, 45, 27
    d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], outline=RED, width=6 * S)
    path = font_path()
    font = ImageFont.truetype(path, 34 * S) if path else ImageFont.load_default()
    text = '60'
    bb = d.textbbox((0, 0), text, font=font)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    d.text((cx * S - tw / 2 - bb[0], cy * S - th / 2 - bb[1]), text, font=font, fill=DARK)
    return finish(im, g)


def danger_turn():
    im = blank()
    g = layer()
    d = ImageDraw.Draw(g)
    pts = bezier([(30, 72), (30, 54), (58, 58), (58, 34)])
    d.line(pts, fill=DARK, width=10 * S, joint='curve')
    dot(d, 30, 72, 5, DARK)
    dot(d, 58, 34, 5, DARK)
    d.polygon([(58 * S, 15 * S), (46 * S, 34 * S), (70 * S, 34 * S)], fill=DARK)
    return finish(im, g)


def danger_intersection():
    im = blank()
    g = layer()
    d = ImageDraw.Draw(g)
    tri = [(45, 17), (16, 71), (74, 71)]
    d.line([(x * S, y * S) for x, y in tri + [tri[0]]], fill=DARK, width=7 * S, joint='curve')
    for x, y in tri:
        dot(d, x, y, 3.5, DARK)
    d.line([(45 * S, 38 * S), (45 * S, 61 * S)], fill=DARK, width=6 * S)
    dot(d, 45, 38, 3, DARK)
    dot(d, 45, 61, 3, DARK)
    d.line([(33 * S, 50 * S), (57 * S, 50 * S)], fill=DARK, width=6 * S)
    dot(d, 33, 50, 3, DARK)
    dot(d, 57, 50, 3, DARK)
    return finish(im, g)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    road_sign().save(OUT / 'kind-200.png')
    danger_turn().save(OUT / 'kind-201.png')
    danger_intersection().save(OUT / 'kind-202.png')
    print('generated', OUT / 'kind-200.png', OUT / 'kind-201.png', OUT / 'kind-202.png')


if __name__ == '__main__':
    main()
