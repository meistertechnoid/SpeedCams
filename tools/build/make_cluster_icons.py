"""Generate vector 6WB cluster camera icons for the five implemented kinds.

Pure Python (no Pillow). Colours follow the documented 6WB firmware palette
(st1ng/nbtevo-carplay-advanced docs/HUD_COLOURS.md): index 11 is the stable
orange/red accent, index 4 is white by day and bright orange at night on every
NaviColorTable, index 9 is black (used as the opaque backplate and cut-outs,
because index 0 is transparent and cannot erase), and index 2 is the secondary
rear-camera tone on kind 4.

White background pixels of the RadarBase source artwork become the black
backplate; red becomes 11, dark/coloured pictograms become 4, and the grey
rear camera of kind 4 becomes 2. Trace outer boundaries of every connected
colour component, simplify the polygons and paint larger components first so
nested glyphs and holes come out correctly. Output is a compact C++ header of
150 x 150 polygons centred in the 221 x 158 cluster buffer.
"""
from pathlib import Path
import math
import re
import struct
import zlib

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'assets' / 'radarbase' / 'big'
OUT = ROOT / 'daemon' / 'radarbase_cluster_icons.hpp'
SIZE = 150
BUF_W, BUF_H = 221, 158
OFFSET_X = (BUF_W - SIZE) // 2
OFFSET_Y = (BUF_H - SIZE) // 2

# Verified 6WB cluster palette roles (NaviColorTable 0/1/2, day and night).
# 11: FC4400 day / C43800 night (accent frame)
# 4:  FCFCFC day / FC4400 night (light pictogram)
# 9:  000000 always (opaque backplate and cut-outs; index 0 is transparent/no-op)
# 2:  secondary rear-camera tone (table dependent: BCBCBC/FC4400 -> C43800/FC4400)
ACCENT, LIGHT, SECONDARY, BACKPLATE = 11, 4, 2, 9
ROLE_RGB = {
    BACKPLATE: (241, 243, 245),
    LIGHT: (28, 30, 33),
    SECONDARY: (132, 136, 140),
    ACCENT: (207, 37, 45),
}
# Source colour prototypes: red hues -> 11, dark/coloured glyphs -> 4,
# white interior -> opaque black backplate 9. Kind 4 keeps its grey rear
# camera as secondary tone 2; other kinds fold grey into light tone 4.
SOURCE_PROTOTYPES = [
    ((241, 243, 245), BACKPLATE),
    ((28, 30, 33), LIGHT),
    ((207, 37, 45), ACCENT),
    ((224, 0, 32), ACCENT),
    ((224, 64, 96), ACCENT),
    ((224, 96, 0), LIGHT),
    ((64, 160, 0), LIGHT),
    ((0, 128, 224), LIGHT),
    ((239, 198, 55), LIGHT),
]


def prototypes(use_secondary):
    return SOURCE_PROTOTYPES + [((132, 136, 140), SECONDARY if use_secondary else LIGHT)]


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
    grid = [[-1] * width for _ in range(height)]
    for y in range(height):
        for x in range(width):
            i = (y * width + x) * 4
            if pixels[i + 3] < 128:
                continue
            grid[y][x] = classify(pixels[i], pixels[i + 1], pixels[i + 2], use_secondary)
    # Drop antialias specks of the secondary rear-camera tone; the connected
    # clock icon is much larger than the threshold.
    if use_secondary:
        seen = [[False] * width for _ in range(height)]
        for y0 in range(height):
            for x0 in range(width):
                if seen[y0][x0] or grid[y0][x0] != SECONDARY:
                    continue
                stack = [(x0, y0)]
                seen[y0][x0] = True
                cells = []
                while stack:
                    x, y = stack.pop()
                    cells.append((x, y))
                    for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                        if (0 <= nx < width and 0 <= ny < height and not seen[ny][nx]
                                and grid[ny][nx] == SECONDARY):
                            seen[ny][nx] = True
                            stack.append((nx, ny))
                if len(cells) < 100:
                    for x, y in cells:
                        grid[y][x] = LIGHT
    keep = sorted({tone for row in grid for tone in row if tone >= 0})
    return grid, keep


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


def dir_of(a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    if dx > 0:
        return 0
    if dy > 0:
        return 1
    if dx < 0:
        return 2
    return 3


def component_loops(cells):
    cell_set = set(cells)
    edges = {}
    def add(a, b):
        edges.setdefault(a, []).append(b)
    for x, y in cells:
        if (x, y - 1) not in cell_set: add((x, y), (x + 1, y))
        if (x + 1, y) not in cell_set: add((x + 1, y), (x + 1, y + 1))
        if (x, y + 1) not in cell_set: add((x + 1, y + 1), (x, y + 1))
        if (x - 1, y) not in cell_set: add((x, y + 1), (x, y))
    used = set()
    loops = []
    for start in list(edges.keys()):
        for first in edges[start]:
            if (start, first) in used:
                continue
            loop = [start]
            prev, cur = start, first
            used.add((start, first))
            while cur != start:
                loop.append(cur)
                outs = [nxt for nxt in edges.get(cur, []) if (cur, nxt) not in used]
                if not outs:
                    loop = []
                    break
                if len(outs) == 1:
                    nxt = outs[0]
                else:
                    indir = dir_of(prev, cur)
                    # Keep the filled cell on the right: right turn, straight, left, back.
                    def turn_key(v):
                        diff = (dir_of(cur, v) - indir) % 4
                        return {1: 0, 0: 1, 3: 2, 2: 3}[diff]
                    nxt = min(outs, key=turn_key)
                used.add((cur, nxt))
                prev, cur = cur, nxt
            if len(loop) < 3:
                continue
            area2 = 0
            for i in range(len(loop)):
                x0, y0 = loop[i]
                x1, y1 = loop[(i + 1) % len(loop)]
                area2 += x0 * y1 - x1 * y0
            if area2 > 0:
                loops.append(loop)
    return loops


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
    # Remove collinear grid points first.
    pts = []
    for p in points:
        if not pts or p != pts[-1]:
            pts.append(p)
    changed = True
    while changed and len(pts) > 3:
        changed = False
        out = []
        n = len(pts)
        for i in range(n):
            a = pts[(i - 1) % n]
            b = pts[i]
            c = pts[(i + 1) % n]
            if (b[0] - a[0]) * (c[1] - b[1]) == (b[1] - a[1]) * (c[0] - b[0]):
                changed = True
            else:
                out.append(b)
        pts = out
    if len(pts) <= 3:
        return pts
    # Split at the farthest point from the first point to close the loop smoothly.
    x0, y0 = pts[0]
    far = max(range(1, len(pts)), key=lambda i: (pts[i][0] - x0) ** 2 + (pts[i][1] - y0) ** 2)
    first = simplify_open(pts[:far + 1], tol)
    second = simplify_open(pts[far:] + [pts[0]], tol)
    return first[:-1] + second[:-1]


def polygon_area2(points):
    area = 0
    for i in range(len(points)):
        x0, y0 = points[i]
        x1, y1 = points[(i + 1) % len(points)]
        area += x0 * y1 - x1 * y0
    return abs(area)


def vectorize(path, kind):
    width, height, pixels = decode_png(path)
    grid, _ = quantize(width, height, pixels, kind)
    base_tol = max(0.35, 0.75 * min(width, height) / 180.0)
    polys = []
    for color, cells in components(grid, width, height):
        if len(cells) < 3:
            continue
        for loop in component_loops(cells):
            if len(loop) < 3:
                continue
            if polygon_area2(loop) < 3:
                continue
            tol = base_tol
            simp = simplify_closed(loop, tol)
            while len(simp) > 99 and tol < 4.0:
                tol *= 1.25
                simp = simplify_closed(loop, tol)
            if len(simp) < 3 or len(simp) > 99:
                continue
            if polygon_area2(simp) < 4:
                continue
            scale = SIZE / float(width if width == height else max(width, height))
            ox = OFFSET_X + (SIZE - width * scale) / 2.0
            oy = OFFSET_Y + (SIZE - height * scale) / 2.0
            pts = []
            for x, y in simp:
                px = int(round(ox + x * scale))
                py = int(round(oy + y * scale))
                if not pts or (px, py) != pts[-1]:
                    pts.append((px, py))
            if len(pts) < 3:
                continue
            polys.append((polygon_area2(simp), color, pts))
    polys.sort(key=lambda item: (-item[0], item[1]))
    return [(color, pts) for _, color, pts in polys]


def main():
    # Only the five camera kinds implemented by the OpenSpeedcam parser get icons.
    kinds = [1, 2, 3, 4, 5]
    all_points = []
    all_polys = []
    entries = []
    max_polys = 0
    max_points = 0
    max_calls = 0
    # Kind 4 has no separate square 180x180 icon in topic 446; trace the native
    # 90x90 RadarBase avatar directly instead of its upscaled copy.
    avatar_kinds = {4}
    avatar_dir = ROOT / 'assets' / 'radarbase' / 'avatars'
    for kind in kinds:
        path = (avatar_dir / f'type-{kind}.png') if kind in avatar_kinds else (SRC / f'kind-{kind}.png')
        if not path.is_file():
            raise FileNotFoundError(path)
        polys = vectorize(path, kind)
        first = len(all_polys)
        calls = 0
        last_color = -1
        for color, pts in polys:
            if color != last_color:
                calls += 1
                last_color = color
            calls += 1
            off = len(all_points)
            all_points.extend(pts)
            all_polys.append((color, len(pts), off))
            max_points = max(max_points, len(pts))
        entries.append((kind, first, len(polys)))
        max_polys = max(max_polys, len(polys))
        max_calls = max(max_calls, calls)
    lines = []
    lines.append('// Generated by tools/build/make_cluster_icons.py. Do not edit by hand.')
    lines.append('// Vector RadarBase camera icons: 150 x 150 polygons centred in 221 x 158.')
    lines.append('// Colours use the verified 6WB palette: 11 accent, 4 light, 9 black backplate, 2 secondary.')
    lines.append('#pragma once')
    lines.append('#include "cluster/hudterm_junction.hpp"')
    lines.append('#include <stdint.h>')
    lines.append('namespace nbt { namespace hudterm { namespace wb {')
    lines.append('enum { ClusterIconSize = %d, ClusterIconX = %d, ClusterIconY = %d };' % (SIZE, OFFSET_X, OFFSET_Y))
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
    print('kinds', len(kinds), 'polys', len(all_polys), 'max_polys', max_polys,
          'max_points', max_points, 'max_calls', max_calls,
          'points', len(all_points), 'header', OUT.stat().st_size)


if __name__ == '__main__':
    main()
