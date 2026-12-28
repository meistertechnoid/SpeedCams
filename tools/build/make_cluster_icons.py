"""Generate clean vector 6WB cluster camera/hazard icons for all implemented kinds.

Kinds 1-5 keep their original framed 150x150 icons (with black backplate) from
the old generator (cluster_icons_legacy.py). The remaining kinds use the clean
128x128 style: kind 7 keeps the original RadarBase pedestrian silhouette without
a frame; kinds 62/64/200-203 are redrawn as simple vector glyphs with
transparent background and small black cut-outs. The "60" of kind 200 uses
integer outlines traced from the QNX NBT system font BMWTARG.ttf (BMWTA_RG,
synthetically emboldened by 1.5 px) and stored in sign_digits_60.py.

Pure Python (no Pillow). Colours use the verified 6WB firmware palette:
index 11 is the stable orange/red accent, 4 is white by day / bright orange at
night, 9 is opaque black used only for cut-outs, and 2 is the secondary
rear-camera tone on kind 4. Background pixels are skipped (transparent).
"""
from pathlib import Path
import math
import struct
import zlib

import cluster_icons_legacy as legacy_generator
import sign_digits_60 as speed_limit_digits

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'assets' / 'radarbase' / 'big'
OUT = ROOT / 'daemon' / 'radarbase_cluster_icons.hpp'
SIZE = 128
BUF_W, BUF_H = 221, 158
OFFSET_X = (BUF_W - SIZE) // 2
OFFSET_Y = (BUF_H - SIZE) // 2
MARGIN = 4

# Kinds 1-5 keep their original 150x150 framed/black-backplate look (the
# 0.7.2/0.7.14 set); the remaining kinds use the clean 128x128 style.
LEGACY_KINDS = (1, 2, 3, 4, 5)
LEGACY_SIZE = 150
LEGACY_X = (BUF_W - LEGACY_SIZE) // 2
LEGACY_Y = (BUF_H - LEGACY_SIZE) // 2

# Verified 6WB cluster palette roles (NaviColorTable 0/1/2, day and night).
ACCENT, LIGHT, SECONDARY, CUTOUT = 11, 4, 2, 9
TRANSPARENT = -1
# Source colour prototypes: red hues -> 11, dark/coloured glyphs -> 4,
# white background/interior -> transparent, grey rear camera (kind 4) -> 2.
SOURCE_PROTOTYPES = [
    ((33, 34, 39), LIGHT),
    ((29, 30, 35), LIGHT),
    ((0, 0, 0), LIGHT),
    ((213, 61, 47), ACCENT),
    ((207, 37, 45), ACCENT),
    ((224, 0, 32), ACCENT),
    ((224, 64, 96), ACCENT),
    ((255, 73, 101), ACCENT),
    ((237, 0, 44), ACCENT),
    ((235, 122, 0), LIGHT),
    ((239, 198, 55), LIGHT),
    ((83, 174, 0), LIGHT),
    ((87, 161, 255), LIGHT),
    ((0, 148, 255), LIGHT),
    ((0, 182, 240), LIGHT),
    ((0, 128, 224), LIGHT),
    ((64, 160, 0), LIGHT),
    ((132, 136, 140), SECONDARY),
    ((146, 147, 149), SECONDARY),
]


def prototypes(use_secondary):
    out = []
    for rgb, role in SOURCE_PROTOTYPES:
        if not use_secondary and role == SECONDARY:
            continue
        out.append((rgb, role))
    return out


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def decode_png(path):
    data = path.read_bytes()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError(f'{path}: not a PNG')
    pos = 8
    idat = bytearray()
    width = height = color = None
    while pos < len(data):
        length = struct.unpack('>I', data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b'IHDR':
            width, height, depth, color, comp, filt, interlace = struct.unpack('>IIBBBBB', body)
            if depth != 8 or comp != 0 or filt != 0 or interlace != 0 or color not in (2, 6):
                raise ValueError(f'{path}: unsupported PNG mode')
        elif kind == b'IDAT':
            idat.extend(body)
        elif kind == b'IEND':
            break
    channels = 4 if color == 6 else 3
    stride = width * channels
    raw = zlib.decompress(bytes(idat))
    pixels = bytearray(height * stride)
    prev = bytearray(stride)
    offset = 0
    for y in range(height):
        ftype = raw[offset]
        offset += 1
        row = bytearray(raw[offset:offset + stride])
        offset += stride
        for i in range(stride):
            a = row[i - channels] if i >= channels else 0
            b = prev[i]
            c = prev[i - channels] if i >= channels else 0
            if ftype == 1:
                row[i] = (row[i] + a) & 255
            elif ftype == 2:
                row[i] = (row[i] + b) & 255
            elif ftype == 3:
                row[i] = (row[i] + ((a + b) >> 1)) & 255
            elif ftype == 4:
                row[i] = (row[i] + paeth(a, b, c)) & 255
            elif ftype != 0:
                raise ValueError(f'{path}: bad PNG filter {ftype}')
        if channels == 4:
            pixels[y * stride:(y + 1) * stride] = row
        else:
            dst = y * width * 4
            for x in range(width):
                pixels[dst + x * 4:dst + x * 4 + 4] = bytes((row[x * 3], row[x * 3 + 1], row[x * 3 + 2], 255))
        prev = row
    return width, height, pixels


def classify(r, g, b, use_secondary):
    # White background and white cut-outs are transparent, not black ink.
    if r >= 230 and g >= 230 and b >= 230:
        return TRANSPARENT
    best = LIGHT
    best_d = 1 << 30
    for (pr, pg, pb), idx in prototypes(use_secondary):
        dr, dg, db = r - pr, g - pg, b - pb
        d = dr * dr + dg * dg + db * db
        if d < best_d:
            best_d = d
            best = idx
    return best


def quantize(width, height, pixels, kind):
    use_secondary = kind == 4
    grid = [[TRANSPARENT] * width for _ in range(height)]
    for y in range(height):
        for x in range(width):
            i = (y * width + x) * 4
            if pixels[i + 3] < 128:
                continue
            role = classify(pixels[i], pixels[i + 1], pixels[i + 2], use_secondary)
            if role == TRANSPARENT:
                continue
            grid[y][x] = role
    if use_secondary:
        # Grey is the rear camera on kind 4; anti-aliased edges of the dark
        # front camera also fall near grey. Keep only the largest grey object
        # as secondary ink and fold its halo into the light glyph.
        comps = components(grid, width, height)
        grey = [cells for color, cells in comps if color == SECONDARY]
        if grey:
            largest = max(len(cells) for cells in grey)
            for cells in grey:
                if len(cells) >= largest * 0.5:
                    continue
                for x, y in cells:
                    grid[y][x] = LIGHT
    return grid


def components(grid, width, height):
    seen = [[False] * width for _ in range(height)]
    result = []
    for y0 in range(height):
        for x0 in range(width):
            color = grid[y0][x0]
            if color < 0 or seen[y0][x0]:
                continue
            stack = [(x0, y0)]
            seen[y0][x0] = True
            cells = []
            while stack:
                x, y = stack.pop()
                cells.append((x, y))
                for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                    if 0 <= nx < width and 0 <= ny < height and not seen[ny][nx] and grid[ny][nx] == color:
                        seen[ny][nx] = True
                        stack.append((nx, ny))
            result.append((color, cells))
    return result


# ---- marching squares -------------------------------------------------------

def marching_loops(cells):
    """Closed iso-contours around a set of 4-connected cells.

    Returns (points, outer, area2): points in source pixels, outer=True when
    the geometric inside of the loop is filled (the contour surrounds a shape),
    False for a hole. Segments are undirected; corners are cut at 45 degrees.
    """
    cell_set = set(cells)
    if not cell_set:
        return []
    minx = min(x for x, _ in cells) - 1
    maxx = max(x for x, _ in cells)
    miny = min(y for _, y in cells) - 1
    maxy = max(y for _, y in cells)

    def val(x, y):
        return 1 if (x, y) in cell_set else 0

    edges = {}

    def add(a, b):
        edges.setdefault(a, set()).add(b)
        edges.setdefault(b, set()).add(a)

    for y in range(miny, maxy + 1):
        for x in range(minx, maxx + 1):
            tl = val(x, y)
            tr = val(x + 1, y)
            br = val(x + 1, y + 1)
            bl = val(x, y + 1)
            code = tl | (tr << 1) | (br << 2) | (bl << 3)
            if code == 0 or code == 15:
                continue
            T = (2 * x + 1, 2 * y)
            R = (2 * x + 2, 2 * y + 1)
            B = (2 * x + 1, 2 * y + 2)
            L = (2 * x, 2 * y + 1)
            segs = []
            if code == 1:
                segs = [(L, T)]
            elif code == 2:
                segs = [(T, R)]
            elif code == 3:
                segs = [(L, R)]
            elif code == 4:
                segs = [(R, B)]
            elif code == 5:
                segs = [(L, T), (R, B)]
            elif code == 6:
                segs = [(T, B)]
            elif code == 7:
                segs = [(L, B)]
            elif code == 8:
                segs = [(B, L)]
            elif code == 9:
                segs = [(T, B)]
            elif code == 10:
                segs = [(T, R), (L, B)]
            elif code == 11:
                segs = [(R, B)]
            elif code == 12:
                segs = [(L, R)]
            elif code == 13:
                segs = [(T, R)]
            elif code == 14:
                segs = [(L, T)]
            for a, b in segs:
                add(a, b)

    def ekey(a, b):
        return (a, b) if a <= b else (b, a)

    used = set()
    loops = []
    for start in list(edges.keys()):
        for first in list(edges[start]):
            if ekey(start, first) in used:
                continue
            loop = [start]
            prev, cur = start, first
            used.add(ekey(prev, cur))
            ok = True
            while cur != start:
                loop.append(cur)
                opts = [v for v in edges.get(cur, ()) if v != prev]
                if not opts:
                    ok = False
                    break
                nxt = opts[0]
                used.add(ekey(cur, nxt))
                prev, cur = cur, nxt
                if len(loop) > 200000:
                    ok = False
                    break
            if not ok or len(loop) < 3:
                continue
            pts = [(p[0] * 0.5, p[1] * 0.5) for p in loop]
            area2 = polygon_area2(pts)
            # Test whether the geometric inside of the contour is filled.
            outer = False
            for i in range(len(pts)):
                x0, y0 = pts[i]
                x1, y1 = pts[(i + 1) % len(pts)]
                dx, dy = x1 - x0, y1 - y0
                ln = math.hypot(dx, dy)
                if ln < 1e-9:
                    continue
                mx, my = (x0 + x1) * 0.5, (y0 + y1) * 0.5
                # In image coordinates (y down): for negative area the interior
                # is on the right, for positive on the left.
                nx, ny = (dy / ln, -dx / ln) if area2 < 0 else (-dy / ln, dx / ln)
                sx = int(round(mx + nx * 0.25))
                sy = int(round(my + ny * 0.25))
                outer = (sx, sy) in cell_set
                break
            loops.append((pts, outer, area2))
    return loops


def polygon_area2(points):
    area = 0.0
    n = len(points)
    for i in range(n):
        x0, y0 = points[i]
        x1, y1 = points[(i + 1) % n]
        area += x0 * y1 - x1 * y0
    return area


def simplify_open(chain, tol):
    if len(chain) <= 2:
        return chain
    keep = [False] * len(chain)
    keep[0] = keep[-1] = True
    stack = [(0, len(chain) - 1)]
    while stack:
        a, b = stack.pop()
        if b <= a + 1:
            continue
        ax, ay = chain[a]
        bx, by = chain[b]
        dx, dy = bx - ax, by - ay
        den = dx * dx + dy * dy
        best_d = -1.0
        best_i = -1
        for i in range(a + 1, b):
            px, py = chain[i]
            if den == 0:
                d = (px - ax) ** 2 + (py - ay) ** 2
            else:
                t = ((px - ax) * dx + (py - ay) * dy) / float(den)
                t = min(1.0, max(0.0, t))
                qx, qy = ax + t * dx, ay + t * dy
                d = (px - qx) ** 2 + (py - qy) ** 2
            if d > best_d:
                best_d = d
                best_i = i
        if best_d > tol * tol:
            keep[best_i] = True
            stack.append((a, best_i))
            stack.append((best_i, b))
    return [chain[i] for i in range(len(chain)) if keep[i]]


def simplify_closed(points, tol):
    pts = []
    for p in points:
        if not pts or (abs(p[0] - pts[-1][0]) > 1e-9 or abs(p[1] - pts[-1][1]) > 1e-9):
            pts.append(p)
    if len(pts) > 1 and abs(pts[0][0] - pts[-1][0]) < 1e-9 and abs(pts[0][1] - pts[-1][1]) < 1e-9:
        pts.pop()
    if len(pts) <= 3:
        return pts
    x0, y0 = pts[0]
    far = max(range(1, len(pts)), key=lambda i: (pts[i][0] - x0) ** 2 + (pts[i][1] - y0) ** 2)
    first = simplify_open(pts[:far + 1], tol)
    second = simplify_open(pts[far:] + [pts[0]], tol)
    return first[:-1] + second[:-1]


def chaikin_closed(points, iterations=1, factor=0.25):
    pts = points
    for _ in range(iterations):
        out = []
        n = len(pts)
        for i in range(n):
            x0, y0 = pts[i]
            x1, y1 = pts[(i + 1) % n]
            out.append((x0 * (1.0 - factor) + x1 * factor, y0 * (1.0 - factor) + y1 * factor))
            out.append((x0 * factor + x1 * (1.0 - factor), y0 * factor + y1 * (1.0 - factor)))
        pts = out
    return pts


def source_path(kind):
    # All five original icons have a 180x180 source in big/. The 90x90 kinds
    # 7/62/64/200-203 are redrawn as vector glyphs below.
    return SRC / f'kind-{kind}.png'


def vectorize_source(path, kind):
    width, height, pixels = decode_png(path)
    if width != 180 or height != 180:
        raise ValueError(f'{path}: expected 180x180 source, got {width}x{height}')
    grid = quantize(width, height, pixels, kind)
    scale = max(width, height) / 180.0
    min_cells = max(8, int(round(28 * scale * scale)))
    min_area = 7.0 * scale * scale
    base_tol = 0.95 * scale
    outers = []
    holes = []
    for color, cells in components(grid, width, height):
        if len(cells) < min_cells:
            continue
        # Drop the outer rounded frame (or a full-bleed background): it touches
        # the source image border. Anti-aliased frame fringes stay in the outer
        # band; the real glyph components are well inside it.
        if any(x == 0 or y == 0 or x == width - 1 or y == height - 1 for x, y in cells):
            continue
        if all(x < 15 or x > width - 16 or y < 15 or y > height - 16 for x, y in cells):
            continue
        for loop, is_outer, area2 in marching_loops(cells):
            if abs(area2) * 0.5 < min_area * (0.5 if is_outer else 1.0):
                continue
            # Outer contours get one smoothing pass; small holes (camera lenses,
            # dots, windows) get two and a finer simplification to stay round.
            smooth = chaikin_closed(loop, 1 if is_outer else 2, 0.25)
            tol = base_tol if is_outer else 0.34 * scale
            simp = simplify_closed(smooth, tol)
            while len(simp) > 99 and tol < 4.0:
                tol *= 1.2
                simp = simplify_closed(smooth, tol)
            if len(simp) < 3 or len(simp) > 99:
                continue
            if abs(polygon_area2(simp)) * 0.5 < min_area * 0.45:
                continue
            if is_outer:
                outers.append((color, simp, abs(polygon_area2(simp)) * 0.5))
            else:
                holes.append((CUTOUT, simp, abs(polygon_area2(simp)) * 0.5))
    return outers, holes


# ---- redrawn 90x90 kinds ----------------------------------------------------

def _poly(points):
    return [(float(x), float(y)) for x, y in points]


def _circle(cx, cy, r, n=20):
    return [(cx + r * math.cos(2.0 * math.pi * i / n), cy + r * math.sin(2.0 * math.pi * i / n)) for i in range(n)]


def _ellipse(cx, cy, rx, ry, n=16):
    return [(cx + rx * math.cos(2.0 * math.pi * i / n), cy + ry * math.sin(2.0 * math.pi * i / n)) for i in range(n)]


def _rect(x0, y0, x1, y1):
    return _poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)])


def _thick_path(points, width):
    """Mitered polygon around an open polyline."""
    half = width * 0.5
    pts = [(float(x), float(y)) for x, y in points]
    left = []
    right = []
    n = len(pts)
    for i, (x, y) in enumerate(pts):
        if i == 0:
            dx, dy = pts[1][0] - x, pts[1][1] - y
        elif i == n - 1:
            dx, dy = x - pts[i - 1][0], y - pts[i - 1][1]
        else:
            ax, ay = x - pts[i - 1][0], y - pts[i - 1][1]
            bx, by = pts[i + 1][0] - x, pts[i + 1][1] - y
            al = math.hypot(ax, ay) or 1.0
            bl = math.hypot(bx, by) or 1.0
            dx, dy = ax / al + bx / bl, ay / al + by / bl
        l = math.hypot(dx, dy) or 1.0
        dx, dy = dx / l, dy / l
        nx, ny = -dy, dx
        # Average tangent keeps the miter short on smooth curves.
        left.append((x + nx * half, y + ny * half))
        right.append((x - nx * half, y - ny * half))
    return left + list(reversed(right))


def _warning_strips():
    # Three accent strips form a hollow warning triangle. The frame is 8 px
    # thick (uniform inset from the incenter) and uses integer coordinates.
    A, B, C = (64, 4), (4, 116), (124, 116)
    a, b, c = (64, 21), (17, 108), (111, 108)
    return [_poly([A, B, b, a]), _poly([B, C, c, b]), _poly([C, A, a, c])]


def _ints(points):
    return [(int(round(x)), int(round(y))) for x, y in points]


def _finish_redraw(polys):
    return [(color, _ints(pts)) for color, pts in polys]


def pedestrian_icon():
    """Original RadarBase pedestrian silhouette and zebra from type-7.png,
    without a frame or black backplate, smoothly traced and fitted to the
    120 px glyph box on integer coordinates."""
    path = ROOT / 'assets' / 'radarbase' / 'avatars' / 'type-7.png'
    if not path.is_file():
        raise FileNotFoundError(path)
    w, h, pixels = decode_png(path)
    grid = quantize(w, h, pixels, 7)
    outers = []
    holes = []
    for color, cells in components(grid, w, h):
        if color != LIGHT or len(cells) < 4:
            continue
        if any(x == 0 or y == 0 or x == w - 1 or y == h - 1 for x, y in cells):
            continue
        for loop, is_outer, area2 in marching_loops(cells):
            if abs(area2) * 0.5 < (2.0 if is_outer else 3.0):
                continue
            smooth = chaikin_closed(loop, 1 if is_outer else 2, 0.25)
            tol = 0.35 if is_outer else 0.22
            simp = simplify_closed(smooth, tol)
            while len(simp) > 99 and tol < 4.0:
                tol *= 1.2
                simp = simplify_closed(smooth, tol)
            if len(simp) < 3 or len(simp) > 99:
                continue
            if abs(polygon_area2(simp)) * 0.5 < 1.2:
                continue
            if is_outer:
                outers.append((LIGHT, simp, abs(polygon_area2(simp)) * 0.5))
            else:
                holes.append((CUTOUT, simp, abs(polygon_area2(simp)) * 0.5))
    raw = sorted(outers, key=lambda item: (-item[2], item[0])) + \
        sorted(holes, key=lambda item: (-item[2], item[0]))
    if not raw:
        raise ValueError('pedestrian glyph not found in type-7.png')
    # Fit the original glyph to the full 120 px icon box, no frame.
    xs = [p[0] for _, pts, _ in raw for p in pts]
    ys = [p[1] for _, pts, _ in raw for p in pts]
    minx, maxx, miny, maxy = min(xs), max(xs), min(ys), max(ys)
    bw, bh = maxx - minx, maxy - miny
    box = float(SIZE - 2 * MARGIN)
    scale = min(box / max(bw, 1e-6), box / max(bh, 1e-6))
    ox = 64.0 - bw * scale * 0.5 - minx * scale
    oy = 64.0 - bh * scale * 0.5 - miny * scale
    glyph = []
    for color, pts, _ in raw:
        q = []
        for x, y in pts:
            px = int(round(ox + x * scale))
            py = int(round(oy + y * scale))
            if not q or q[-1] != (px, py):
                q.append((px, py))
        if len(q) > 1 and q[0] == q[-1]:
            q.pop()
        if len(q) >= 3 and abs(polygon_area2(q)) >= 2.0:
            glyph.append((color, q))
    return glyph


def redraw_icon(kind):
    """Clean simple vector shapes for the low-resolution kinds.

    Every coordinate, radius, stroke width and size is an integer in the
    0..128 design box; the largest bbox dimension is exactly 120 so no
    fractional scaling is needed.
    """
    strips = _warning_strips()
    if kind == 62:
        # Bad road: warning triangle with an uneven two-hump road.
        polys = [(ACCENT, p) for p in strips]
        polys.append((LIGHT, _poly([(34, 96), (34, 90), (41, 86), (48, 88), (54, 80),
                                    (61, 72), (68, 74), (74, 82), (79, 87), (85, 82),
                                    (90, 86), (93, 91), (93, 96)])))
        return _finish_redraw(polys)
    if kind == 64:
        # Speed bump: warning triangle with one smooth hump above a baseline.
        polys = [(ACCENT, p) for p in strips]
        polys.append((LIGHT, _poly([(48, 95), (49, 89), (54, 82), (59, 77), (64, 76),
                                    (69, 77), (74, 82), (79, 89), (80, 95)])))
        polys.append((LIGHT, _rect(36, 93, 92, 99)))
        return _finish_redraw(polys)
    if kind == 200:
        # Speed limit sign: 10 px accent ring (black inner cut-out) and light
        # "60" traced from BMWTARG.ttf (QNX NBT system font, +1.5 px synthetic
        # emboldening). The glyph pair is a centred 78x56 px integer box
        # inside the r=50 inner field; its two counters are painted in black
        # cut-out ink. Outer radius 60 gives the 120 px bbox.
        polys = [
            (ACCENT, _circle(64, 64, 60, 28)),
            (CUTOUT, _circle(64, 64, 50, 28)),
        ]
        polys.extend((LIGHT, _poly(pts)) for pts in speed_limit_digits.OUTERS)
        polys.extend((CUTOUT, _poly(pts)) for pts in speed_limit_digits.HOLES)
        return _finish_redraw(polys)
    if kind == 201:
        # Dangerous turn: bold S-curved arrow pointing up-right. The arrow
        # spans y=4..124 (120 px) and x=24..104 (80 px), centred on x=64.
        ctrl = [(24, 118), (80, 120), (22, 54), (78, 26)]
        line = []
        for i in range(21):
            t = i / 20.0
            mt = 1.0 - t
            x = mt ** 3 * ctrl[0][0] + 3 * mt ** 2 * t * ctrl[1][0] + 3 * mt * t ** 2 * ctrl[2][0] + t ** 3 * ctrl[3][0]
            y = mt ** 3 * ctrl[0][1] + 3 * mt ** 2 * t * ctrl[1][1] + 3 * mt * t ** 2 * ctrl[2][1] + t ** 3 * ctrl[3][1]
            line.append((x, y))
        tip = (104, 4)
        base = (78, 28)
        dx, dy = tip[0] - base[0], tip[1] - base[1]
        ln = math.hypot(dx, dy)
        perp = (-dy / ln, dx / ln)
        polys = [
            (LIGHT, _thick_path(line, 12)),
            (LIGHT, _poly([tip, (base[0] + perp[0] * 16, base[1] + perp[1] * 16),
                           (base[0] - perp[0] * 16, base[1] - perp[1] * 16)])),
        ]
        return _finish_redraw(polys)
    if kind == 202:
        # Dangerous intersection: warning triangle with a cross.
        polys = [(ACCENT, p) for p in strips]
        polys.append((LIGHT, _rect(59, 53, 69, 95)))
        polys.append((LIGHT, _rect(46, 67, 82, 77)))
        return _finish_redraw(polys)
    if kind == 203:
        # Other danger: warning triangle with an exclamation mark.
        polys = [(ACCENT, p) for p in strips]
        polys.append((LIGHT, _poly([(59, 51), (69, 51), (67, 84), (61, 84)])))
        polys.append((LIGHT, _circle(64, 94, 6, 14)))
        return _finish_redraw(polys)
    raise KeyError(kind)


# ---- shared build -----------------------------------------------------------

def build_icons():
    kinds = [1, 2, 3, 4, 5, 7, 62, 64, 200, 201, 202, 203]
    icons = []
    legacy = legacy_generator.legacy_icons(LEGACY_KINDS)
    for kind in kinds:
        if kind in legacy:
            result = [(color, list(pts)) for color, pts in legacy[kind]]
            if not result:
                raise ValueError(f'kind {kind}: no legacy polygons')
            for color, pts in result:
                if len(pts) > 99:
                    raise ValueError(f'kind {kind}: legacy polygon with {len(pts)} points exceeds 99')
                for x, y in pts:
                    if not isinstance(x, int) or not isinstance(y, int):
                        raise ValueError(f'kind {kind}: non-integer legacy point')
                    if x < LEGACY_X or x > LEGACY_X + LEGACY_SIZE or y < LEGACY_Y or y > LEGACY_Y + LEGACY_SIZE:
                        raise ValueError(f'kind {kind}: legacy point outside its {LEGACY_SIZE} box')
            icons.append((kind, result))
            continue
        if kind in (1, 2, 3, 4, 5):
            path = source_path(kind)
            if not path.is_file():
                raise FileNotFoundError(path)
            outers, holes = vectorize_source(path, kind)
            ordered = sorted(outers, key=lambda item: (-item[2], item[0])) + \
                sorted(holes, key=lambda item: (-item[2], item[0]))
            raw = [(color, pts) for color, pts, _ in ordered]
        elif kind == 7:
            raw = pedestrian_icon()
        else:
            raw = [(color, pts) for color, pts in redraw_icon(kind)]
        if not raw:
            raise ValueError(f'kind {kind}: no polygons generated')
        # Fit all contours of this icon into the centred SIZE square (preserve
        # aspect ratio, leave a small margin around the glyph).
        xs = [p[0] for _, pts in raw for p in pts]
        ys = [p[1] for _, pts in raw for p in pts]
        minx, maxx, miny, maxy = min(xs), max(xs), min(ys), max(ys)
        bw, bh = maxx - minx, maxy - miny
        scale = min((SIZE - 2 * MARGIN) / max(bw, 1e-6), (SIZE - 2 * MARGIN) / max(bh, 1e-6))
        ox = MARGIN + (SIZE - 2 * MARGIN - bw * scale) * 0.5 - minx * scale
        oy = MARGIN + (SIZE - 2 * MARGIN - bh * scale) * 0.5 - miny * scale
        local = []
        for color, pts in raw:
            q = []
            for x, y in pts:
                px = int(round(ox + x * scale))
                py = int(round(oy + y * scale))
                if not q or (px, py) != q[-1]:
                    q.append((px, py))
            if len(q) > 1 and q[0] == q[-1]:
                q.pop()
            if len(q) >= 3 and abs(polygon_area2(q)) >= 2.0:
                local.append((color, q))
        # Offset the fitted local coordinates into the 221x158 buffer.
        result = []
        for color, pts in local:
            out = []
            for x, y in pts:
                px = OFFSET_X + int(round(x))
                py = OFFSET_Y + int(round(y))
                if not out or (px, py) != out[-1]:
                    out.append((px, py))
            if len(out) > 1 and out[0] == out[-1]:
                out.pop()
            if len(out) >= 3:
                result.append((color, out))
        if not result:
            raise ValueError(f'kind {kind}: all polygons collapsed')
        if abs(scale - 1.0) > 1e-9:
            raise ValueError(f'kind {kind}: redrawn icon needs fractional scale {scale}')
        for color, pts in result:
            for x, y in pts:
                if not isinstance(x, int) or not isinstance(y, int):
                    raise ValueError(f'kind {kind}: non-integer point')
                if x < OFFSET_X or x > OFFSET_X + SIZE or y < OFFSET_Y or y > OFFSET_Y + SIZE:
                    raise ValueError(f'kind {kind}: point outside icon box')
        xs = [x for _, pts in result for x, _ in pts]
        ys = [y for _, pts in result for _, y in pts]
        if max(max(xs) - min(xs), max(ys) - min(ys)) != SIZE - 2 * MARGIN:
            raise ValueError(f'kind {kind}: icon bbox is not {SIZE - 2 * MARGIN} px: '
                             f'{max(xs) - min(xs)}x{max(ys) - min(ys)}')
        icons.append((kind, result))
    return icons


def write_header(icons):
    all_polys = []
    all_points = []
    entries = []
    max_polys = 0
    max_points = 0
    max_calls = 0
    for kind, icon in icons:
        first = len(all_polys)
        calls = 0
        last_color = -1
        for color, pts in icon:
            if len(pts) > 99:
                raise ValueError(f'kind {kind}: polygon with {len(pts)} points exceeds 99')
            if color != last_color:
                calls += 1
                last_color = color
            calls += 1
            off = len(all_points)
            all_points.extend(pts)
            all_polys.append((color, len(pts), off))
            max_points = max(max_points, len(pts))
        entries.append((kind, first, len(icon)))
        max_polys = max(max_polys, len(icon))
        max_calls = max(max_calls, calls)
    lines = []
    lines.append('// Generated by tools/build/make_cluster_icons.py. Do not edit by hand.')
    lines.append(f'// Kinds 1-5: original framed/backplate icons {LEGACY_SIZE} x {LEGACY_SIZE} centred in 221 x 158.')
    lines.append(f'// Other kinds: clean transparent icons {SIZE} x {SIZE}; colours 11 accent, 4 light, 9 cut-outs, 2 secondary.')
    lines.append('#pragma once')
    lines.append('#include "cluster/hudterm_junction.hpp"')
    lines.append('#include <stdint.h>')
    lines.append('namespace nbt { namespace hudterm { namespace wb {')
    lines.append('enum { ClusterIconSize = %d, ClusterIconX = %d, ClusterIconY = %d };' % (SIZE, OFFSET_X, OFFSET_Y))
    lines.append('enum { LegacyClusterIconSize = %d, LegacyClusterIconX = %d, LegacyClusterIconY = %d };'
                 % (LEGACY_SIZE, LEGACY_X, LEGACY_Y))
    lines.append('struct ClusterIconPoly { unsigned char colour; unsigned short points, offset; };')
    lines.append('struct ClusterIconEntry { unsigned short kind, first, count; };')
    lines.append('static const ClusterIconEntry kClusterIconEntries[] = {')
    for kind, first, count in entries:
        lines.append('    {%d, %d, %d},' % (kind, first, count))
    lines.append('};')
    lines.append('static const ClusterIconPoly kClusterIconPolys[%d] = {' % len(all_polys))
    for color, n, off in all_polys:
        lines.append('    {%d, %d, %d},' % (color, n, off))
    lines.append('};')
    lines.append('static const short kClusterIconPoints[%d][2] = {' % len(all_points))
    for x, y in all_points:
        lines.append('    {%d, %d},' % (x, y))
    lines.append('};')
    lines.append('inline bool clusterIcon(int kind, Picture& out) {')
    lines.append('    const ClusterIconEntry* found = 0;')
    lines.append('    for (unsigned i = 0; i < sizeof(kClusterIconEntries)/sizeof(kClusterIconEntries[0]); ++i)')
    lines.append('        if (kClusterIconEntries[i].kind == kind) { found = &kClusterIconEntries[i]; break; }')
    lines.append('    if (!found) return false;')
    lines.append('    for (unsigned p = 0; p < found->count; ++p) {')
    lines.append('        const ClusterIconPoly& src = kClusterIconPolys[found->first + p];')
    lines.append('        Item item;')
    lines.append('        item.colour = src.colour;')
    lines.append('        item.poly.type = kPolygon;')
    lines.append('        for (unsigned i = 0; i < src.points; ++i) {')
    lines.append('            const short* pt = kClusterIconPoints[src.offset + i];')
    lines.append('            item.poly.pts.push_back(shapes::pt(pt[0], pt[1]));')
    lines.append('        }')
    lines.append('        out.push_back(item);')
    lines.append('    }')
    lines.append('    return true;')
    lines.append('}')
    lines.append('} } }')
    OUT.write_text('\n'.join(lines) + '\n', encoding='utf8')
    return {
        'kinds': len(icons), 'polys': len(all_polys), 'max_polys': max_polys,
        'max_points': max_points, 'max_calls': max_calls,
        'points': len(all_points), 'header': OUT.stat().st_size,
    }


def main():
    icons = build_icons()
    info = write_header(icons)
    print('kinds', info['kinds'], 'polys', info['polys'], 'max_polys', info['max_polys'],
          'max_points', info['max_points'], 'max_calls', info['max_calls'],
          'points', info['points'], 'header', info['header'])


if __name__ == '__main__':
    main()
