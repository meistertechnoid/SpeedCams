"""Development preview: render 6WB cluster icon header(s) on a 221x158 field.

Usage:
  python tools/build/make_cluster_icon_preview.py OUT.png [--before OLD.hpp] [--after NEW.hpp]

Requires Pillow (preview only; the generator and firmware build stay pure Python).
"""
from pathlib import Path
import argparse
import re
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]

LABELS = {
    1: '1 · Стационарная камера',
    2: '2 · Стационарный пост ДПС',
    3: '3 · Красный свет / СТОП-линия',
    4: '4 · Секционная / парная камера',
    5: '5 · Мобильная засада / тренога',
    7: '7 · Опасный пешеходный переход',
    62: '62 · Плохая дорога / неровность',
    64: '64 · Лежачий полицейский',
    200: '200 · Ограничение скорости / знак',
    201: '201 · Опасный поворот',
    202: '202 · Опасный перекрёсток',
    203: '203 · Прочая опасность',
}
KINDS = [1, 2, 3, 4, 5, 7, 62, 64, 200, 201, 202, 203]
# Verified 6WB day palette on the dark cluster field.
COLORS = {
    11: (252, 68, 0),      # accent: FC4400
    4: (252, 252, 252),    # light: FCFCFC
    9: (0, 0, 0),          # opaque cut-out
    2: (188, 188, 188),    # secondary: BCBCBC
    'bg': (10, 12, 16),
}


def parse_header(path):
    text = Path(path).read_text('utf8')
    m = re.search(r'(?<!Legacy)ClusterIconSize\s*=\s*(\d+),\s*ClusterIconX\s*=\s*(\d+),\s*ClusterIconY\s*=\s*(\d+)', text)
    size, x, y = (int(m.group(i)) for i in (1, 2, 3))
    lm = re.search(r'LegacyClusterIconSize\s*=\s*(\d+),\s*LegacyClusterIconX\s*=\s*(\d+),\s*LegacyClusterIconY\s*=\s*(\d+)', text)
    legacy = tuple(int(lm.group(i)) for i in (1, 2, 3)) if lm else None
    def block(name):
        mm = re.search(re.escape(name) + r'[^=]*=\s*\{(.*?)\n\};', text, re.S)
        if not mm:
            raise ValueError('missing ' + name)
        return mm.group(1)
    entries = [(int(a), int(b), int(c)) for a, b, c in re.findall(r'\{(\d+),\s*(\d+),\s*(\d+)\}', block('kClusterIconEntries'))]
    polys = [(int(a), int(b), int(c)) for a, b, c in re.findall(r'\{(\d+),\s*(\d+),\s*(\d+)\}', block('kClusterIconPolys'))]
    points = [(int(a), int(b)) for a, b in re.findall(r'\{(-?\d+),\s*(-?\d+)\}', block('kClusterIconPoints'))]
    icons = {}
    for kind, first, count in entries:
        items = []
        for i in range(count):
            color, n, off = polys[first + i]
            items.append((color, points[off:off + n]))
        icons[kind] = items
    return {'size': size, 'x': x, 'y': y, 'legacy': legacy, 'icons': icons}


def font(size, bold=False):
    names = ['C:/Windows/Fonts/segoeuib.ttf' if bold else 'C:/Windows/Fonts/segoeui.ttf',
             'C:/Windows/Fonts/dejavu/DejaVuSans-Bold.ttf' if bold else 'C:/Windows/Fonts/dejavu/DejaVuSans.ttf',
             '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf' if bold else '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf']
    for n in names:
        try:
            return ImageFont.truetype(n, size)
        except OSError:
            pass
    return ImageFont.load_default()


def draw_field(draw, im, x0, y0, scale, parsed, kind):
    w, h = 221, 158
    draw.rectangle([x0, y0, x0 + w * scale, y0 + h * scale], fill=COLORS['bg'], outline=(44, 48, 56), width=1)
    # Guide cross showing the 221x158 buffer centre.
    cx, cy = x0 + w * scale // 2, y0 + h * scale // 2
    draw.line([cx - 6, cy, cx + 6, cy], fill=(38, 42, 50), width=1)
    draw.line([cx, cy - 6, cx, cy + 6], fill=(38, 42, 50), width=1)
    for color, pts in parsed['icons'][kind]:
        fill = COLORS.get(color, (255, 0, 255))
        poly = [(x0 + px * scale, y0 + py * scale) for px, py in pts]
        draw.polygon(poly, fill=fill)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out', type=Path)
    ap.add_argument('--before', type=Path, default=None)
    ap.add_argument('--after', type=Path, default=ROOT / 'daemon' / 'radarbase_cluster_icons.hpp')
    args = ap.parse_args()
    after = parse_header(args.after)
    before = parse_header(args.before) if args.before else None

    scale = 2
    card_w, card_h = 221 * scale, 158 * scale
    cols = 3
    pair = before is not None
    cell_w = (card_w * (2 if pair else 1) + (18 if pair else 0))
    gap_x, gap_y = 28, 30
    margin = 34
    title_h = 128
    label_h = 34
    rows = (len(KINDS) + cols - 1) // cols
    width = margin * 2 + cols * cell_w + (cols - 1) * gap_x
    height = title_h + margin + rows * (card_h + label_h + gap_y) + margin // 2
    im = Image.new('RGB', (width, height), (16, 18, 22))
    draw = ImageDraw.Draw(im)
    f_title = font(34, True)
    f_sub = font(18)
    f_label = font(17, True)
    f_small = font(14)
    title = 'SpeedCam · 6WB — большие иконки'
    if pair:
        title += ' · было / стало'
    draw.text((margin, 24), title, font=f_title, fill=(240, 243, 247))
    sub = ('Типы 1–5: старые 150×150 с рамкой и подложкой · 7/62/64/200–203: чистые 128×128 · '
           'знак 60: BMWTARG.ttf (QNX) +1,5 px · целые размеры · палитра 6WB 11/4/9/2')
    draw.text((margin, 72), sub, font=f_sub, fill=(154, 163, 174))
    for idx, kind in enumerate(KINDS):
        col = idx % cols
        row = idx // cols
        x = margin + col * (cell_w + gap_x)
        y = title_h + margin + row * (card_h + label_h + gap_y)
        if pair:
            draw_field(draw, im, x, y, scale, before, kind)
            draw_field(draw, im, x + card_w + 18, y, scale, after, kind)
            draw.text((x + 6, y + 6), 'было', font=f_small, fill=(230, 154, 100))
            draw.text((x + card_w + 24, y + 6), 'стало', font=f_small, fill=(120, 220, 160))
            label = LABELS[kind]
            draw.text((x, y + card_h + 8), label, font=f_label, fill=(222, 227, 233))
            if after.get('legacy') and kind <= 5:
                asz, ax, ay = after['legacy']
            else:
                asz, ax, ay = after['size'], after['x'], after['y']
            draw.text((x + card_w + 18, y + card_h + 8), f'{asz}×{asz} · {ax},{ay}',
                      font=f_small, fill=(135, 145, 158))
        else:
            draw_field(draw, im, x, y, scale, after, kind)
            draw.text((x, y + card_h + 8), LABELS[kind], font=f_label, fill=(222, 227, 233))
    args.out.parent.mkdir(parents=True, exist_ok=True)
    im.save(args.out)
    print(args.out, im.size)


if __name__ == '__main__':
    main()
