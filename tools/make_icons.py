#!/usr/bin/env python3
"""Generate Pascal's icons (12x12 emblem, 8x8 16-pixel mark, and monochrome mark) for desktop and Android.

    python3 tools/make_icons.py
"""
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
ICONS = ROOT / 'assets/icons'
LAUNCHER_IMG = ROOT / 'launcher_assets/img'
ANDROID_RES = ROOT / 'android/res'

BADGE_HEX = '#DCE7F7'
BADGE_RGBA = (0xDC, 0xE7, 0xF7, 0xFF)

PAL = {
    '.': None,
    'K': '#090D1E',  # obsidian nose / dark ink
    'I': '#111845',  # midnight-indigo ear inner & eye mask
    'B': '#1230CC',  # royal ultramarine / cobalt coat & V-crown
    'R': '#0C2196',  # deep cobalt shaggy wolf ruff
    'E': '#94AAD8',  # cool slate-periwinkle ear tips
    'W': '#DFF2FF',  # icy sky-white brow band
    'M': '#F7FCFF',  # snow-white lupine snout
    'S': '#B6CCE8',  # ice-blue cheek shade
    'C': '#E61C28',  # crimson-red eyes
}

# 12x12 primary pixel crest (exact mirror symmetry across cols 0..11)
GRID_12 = (
    '.E........E.',
    '.EE......EE.',
    '.EIIB..BIIE.',
    '.IBBBBBBBBI.',
    'IIBWWBBWWBII',
    'BIBWWWWWWBIB',
    'BIICIIIICIIB',
    'RBISMMMMSIBR',
    'RBBMMMMMMBBR',
    '.RBMMKKMMBR.',
    '..RBBMMBBR..',
    '...RR..RR...',
)

# 8x8 simplified mark for 16x16 icons (2x2 screen pixels per cell inside 16x16)
GRID_8 = (
    'E......E',
    'EI.BB.IE',
    'IBWBBWBI',
    'IBWWWWBI',
    'IICIICII',
    'RBMMMMBR',
    '.RMKKMR.',
    '..RRRR..',
)

# 12x12 single-color silhouette for Android themed monochrome icons & one-color SVG
GRID_12_MONO = (
    '.#........#.',
    '.##......##.',
    '.####..####.',
    '.##########.',
    '###......###',
    '############',
    '###.####.###',
    '############',
    '###......###',
    '.###.##.###.',
    '..########..',
    '...##..##...',
)


def hex_rgba(h: str) -> tuple[int, int, int, int]:
    h = h.lstrip('#')
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), 255)


def runs_of(grid):
    """Merge horizontal runs of identical non-empty cells to avoid subpixel seams in SVG/Android XML."""
    for y, row in enumerate(grid):
        x = 0
        n = len(row)
        while x < n:
            ch = row[x]
            end = x + 1
            while end < n and row[end] == ch:
                end += 1
            if ch != '.':
                yield x, y, end - x, ch
            x = end


def render_mark(grid, scale: int, palette=PAL) -> Image.Image:
    h, w = len(grid), len(grid[0])
    im = Image.new('RGBA', (w * scale, h * scale), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for x, y, run_w, ch in runs_of(grid):
        col = '#FFFFFF' if ch == '#' else palette[ch]
        if col:
            d.rectangle((x * scale, y * scale, (x + run_w) * scale - 1, (y + 1) * scale - 1), fill=hex_rgba(col))
    return im


def render_badge(size: int) -> Image.Image:
    """Rounded squircle badge with exact integer-scaled pixel mark (GRID_8 at 16px, GRID_12 at >=24px)."""
    k = 4 if size < 256 else 2
    S = size * k
    mask = Image.new('L', (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, S - 1, S - 1), round(S * 0.22), fill=255)
    badge = Image.new('RGBA', (size, size), BADGE_RGBA)
    badge.putalpha(mask.resize((size, size), Image.Resampling.LANCZOS))

    if size <= 20:
        # 16x16: 12x12 fits at exact 1:1 (12x12 centered with 2px margin all around, zero corner clipping!)
        mark = render_mark(GRID_12, 1)
    elif size == 32:
        mark = render_mark(GRID_12, 2)   # 24x24 centered in 32x32
    elif size == 48:
        mark = render_mark(GRID_12, 3)   # 36x36 centered in 48x48
    elif size == 64:
        mark = render_mark(GRID_12, 4)   # 48x48 centered in 64x64
    elif size == 128:
        mark = render_mark(GRID_12, 8)   # 96x96 centered in 128x128
    elif size == 256:
        mark = render_mark(GRID_12, 16)  # 192x192 centered in 256x256
    elif size == 512:
        mark = render_mark(GRID_12, 32)  # 384x384 centered in 512x512
    else:
        scale = max(1, (size * 3 // 4) // 12)
        mark = render_mark(GRID_12, scale)

    layer = Image.new('RGBA', (size, size), (0, 0, 0, 0))
    layer.paste(mark, ((size - mark.width) // 2, (size - mark.height) // 2))
    out = Image.alpha_composite(badge, layer)
    out.putalpha(badge.getchannel('A'))
    return out


def write_svg_mark(grid, path: Path, mono=False):
    h, w = len(grid), len(grid[0])
    lines = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" shape-rendering="crispEdges">']
    for x, y, run_w, ch in runs_of(grid):
        col = '#111845' if mono else PAL[ch]
        lines.append(f'  <rect x="{x}" y="{y}" width="{run_w}" height="1" fill="{col}"/>')
    lines.append('</svg>\n')
    path.write_text('\n'.join(lines), encoding='utf-8')


def write_svg_badge(path: Path):
    lines = [
        '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16">',
        f'  <rect x="0" y="0" width="16" height="16" rx="3.5" fill="{BADGE_HEX}"/>',
        '  <g transform="translate(2,2)" shape-rendering="crispEdges">',
    ]
    for x, y, run_w, ch in runs_of(GRID_12):
        lines.append(f'    <rect x="{x}" y="{y}" width="{run_w}" height="1" fill="{PAL[ch]}"/>')
    lines.extend(['  </g>', '</svg>\n'])
    path.write_text('\n'.join(lines), encoding='utf-8')


def write_android_vector(grid, path: Path, mono=False):
    """108dp adaptive icon vector: 12x12 grid at 4dp/cell = 48x48dp centered at (30,30)..(78,78), well inside 66dp safe zone."""
    by_color: dict[str, list[str]] = {}
    for x, y, run_w, ch in runs_of(grid):
        col = '#FFFFFF' if mono else PAL[ch]
        X, Y, W, H = 30 + x * 4, 30 + y * 4, run_w * 4, 4
        by_color.setdefault(col, []).append(f'M{X},{Y}h{W}v{H}h-{W}z')
    lines = [
        '<?xml version="1.0" encoding="utf-8"?>',
        '<vector xmlns:android="http://schemas.android.com/apk/res/android"',
        '    android:width="108dp" android:height="108dp"',
        '    android:viewportWidth="108" android:viewportHeight="108">',
    ]
    for col, cmds in by_color.items():
        lines.append(f'    <path android:fillColor="{col}" android:pathData="{"".join(cmds)}" />')
    lines.append('</vector>\n')
    path.write_text('\n'.join(lines), encoding='utf-8')


def write_ico_exact(frames: list[Image.Image], path: Path):
    """Write a standard Windows .ico preserving exact pixel frames (32-bit DIB for <256px, PNG for 256px)."""
    import io, struct
    entries, blobs = [], []
    for im in frames:
        rgba = im.convert('RGBA')
        w, h = rgba.size
        if w >= 256:
            buf = io.BytesIO()
            rgba.save(buf, format='PNG', optimize=True)
            payload = buf.getvalue()
        else:
            # Bottom-up 32-bit BGRA DIB + 1-bit padded AND mask
            bih = struct.pack('<IIIHHIIIIII', 40, w, h * 2, 1, 32, 0, w * h * 4, 0, 0, 0, 0)
            xor_rows, and_rows = [], []
            stride_and = ((w + 31) // 32) * 4
            px = rgba.load()
            for y in range(h - 1, -1, -1):
                row_bgra = bytearray()
                row_and = bytearray(stride_and)
                for x in range(w):
                    r, g, b, a = px[x, y]
                    row_bgra.extend((b, g, r, a))
                    if a == 0:
                        row_and[x >> 3] |= (0x80 >> (x & 7))
                xor_rows.append(bytes(row_bgra))
                and_rows.append(bytes(row_and))
            payload = bih + b''.join(xor_rows) + b''.join(and_rows)
        entries.append((0 if w >= 256 else w, 0 if h >= 256 else h, len(payload)))
        blobs.append(payload)

    offset = 6 + 16 * len(entries)
    out = bytearray(struct.pack('<HHH', 0, 1, len(entries)))
    for w_b, h_b, size in entries:
        out.extend(struct.pack('<BBBBHHII', w_b, h_b, 0, 0, 1, 32, size, offset))
        offset += size
    for blob in blobs:
        out.extend(blob)
    path.write_bytes(bytes(out))


def write_tga_rgba(im: Image.Image, path: Path):
    """Uncompressed 32-bit BGRA top-left-origin TGA for recomp-ui brand_game.tga & window_icon_path."""
    rgba = im.convert('RGBA')
    w, h = rgba.size
    header = bytearray(18)
    header[2] = 2            # uncompressed true-color
    header[12:14] = w.to_bytes(2, 'little')
    header[14:16] = h.to_bytes(2, 'little')
    header[16] = 32          # 32 bpp
    header[17] = 0x20 | 8    # top-left origin + 8 alpha bits
    raw = rgba.tobytes()
    bgra = bytearray(len(raw))
    bgra[0::4] = raw[2::4]
    bgra[1::4] = raw[1::4]
    bgra[2::4] = raw[0::4]
    bgra[3::4] = raw[3::4]
    path.write_bytes(bytes(header) + bytes(bgra))


def main():
    assert all(len(r) == 12 and r == r[::-1] for r in GRID_12), 'GRID_12 must be 12x12 mirror-symmetrical'
    assert all(len(r) == 8 and r == r[::-1] for r in GRID_8), 'GRID_8 must be 8x8 mirror-symmetrical'
    assert all(len(r) == 12 and r == r[::-1] for r in GRID_12_MONO), 'GRID_12_MONO must be 12x12 mirror-symmetrical'

    ICONS.mkdir(parents=True, exist_ok=True)
    LAUNCHER_IMG.mkdir(parents=True, exist_ok=True)
    (ANDROID_RES / 'drawable').mkdir(parents=True, exist_ok=True)

    # Master SVGs
    write_svg_badge(ICONS / 'pascal.svg')
    write_svg_mark(GRID_12, ICONS / 'pascal-mark.svg')
    write_svg_mark(GRID_8, ICONS / 'pascal-16.svg')
    write_svg_mark(GRID_12_MONO, ICONS / 'pascal-mono.svg', mono=True)

    # PNGs, Windows .ico (pre-rendered exact frames), and macOS .icns
    badges = {s: render_badge(s) for s in (16, 32, 48, 64, 128, 256, 512, 1024)}
    badges[512].save(ICONS / 'pascal.png', optimize=True)
    badges[256].save(ICONS / 'pascal-256.png', optimize=True)
    badges[48].save(ICONS / 'pascal-48.png', optimize=True)
    badges[32].save(ICONS / 'pascal-32.png', optimize=True)
    badges[16].save(ICONS / 'pascal-16.png', optimize=True)

    # Multi-size Windows .ico embedding exact integer-rendered frames
    write_ico_exact([badges[16], badges[32], badges[48], badges[64], badges[256]], ICONS / 'pascal.ico')

    # macOS .icns
    badges[1024].save(
        ICONS / 'pascal.icns',
        format='ICNS',
        append_images=[badges[16], badges[32], badges[64], badges[128], badges[256], badges[512]],
    )

    # Linux freedesktop .desktop entry
    (ICONS / 'io.github.devberry_m.pascal.desktop').write_text(
        '[Desktop Entry]\n'
        'Type=Application\n'
        'Name=Pascal\n'
        'Comment=Native static-recompilation port of a 1992 RPG\n'
        'Exec=pascal\n'
        'Icon=pascal\n'
        'Categories=Game;RolePlaying;\n'
        'Terminal=false\n',
        encoding='utf-8',
    )

    # Launcher brand mark & launcher window icon (64x64 crisp badge TGA)
    write_tga_rgba(badges[64], LAUNCHER_IMG / 'brand_game.tga')

    # Android adaptive foreground + monochrome vectors
    write_android_vector(GRID_12, ANDROID_RES / 'drawable/pascal_icon.xml', mono=False)
    write_android_vector(GRID_12_MONO, ANDROID_RES / 'drawable/pascal_icon_mono.xml', mono=True)
    print('Generated all desktop, launcher, and Android icon assets.')


if __name__ == '__main__':
    main()
