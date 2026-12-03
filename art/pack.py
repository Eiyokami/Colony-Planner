"""Pack rendered sprites into DXT5 (BC3) texture pages with mipmaps plus a binary index.
usage: python3 -I pack.py RENDERDIR OUTDIR [PAGE=2048]
Output: OUTDIR/sprites.cpa (index) and OUTDIR/sprites_<n>.dds (pages)."""
import sys, os, json, struct, io
import numpy as np
from PIL import Image

RD, OD = sys.argv[1], sys.argv[2]
PAGE = int(sys.argv[3]) if len(sys.argv) > 3 else 2048
PAD = 4          # gap between sprites, so the smaller mip levels do not bleed into each other
MIPS = 5         # 2048, 1024, 512, 256, 128

def bleed(a):
    """Give fully transparent pixels the colour of their nearest visible neighbour (no dark fringes)."""
    rgb = a[..., :3].astype(np.float32); al = a[..., 3]
    known = al > 0
    for _ in range(PAD + 2):
        if known.all(): break
        acc = np.zeros_like(rgb); cnt = np.zeros(al.shape, np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            k = np.roll(known, (dy, dx), (0, 1)); c = np.roll(rgb, (dy, dx), (0, 1))
            acc += c * k[..., None]; cnt += k
        new = (~known) & (cnt > 0)
        rgb[new] = acc[new] / cnt[new][:, None]; known = known | new
    out = a.copy(); out[..., :3] = rgb.clip(0, 255).astype(np.uint8)
    return out

def overlay(B, C):
    """The layer that turns level 1 (B) into level L (C) when drawn over it, with straight alpha.
    Exact where C covers at least as much as B (levels only add things); 0 where nothing changed."""
    b = B.astype(np.float32) / 255; c = C.astype(np.float32) / 255
    diff = np.abs(b - c).max(axis=2) > 40 / 255   # below this it is render noise, not a change
    for _ in range(1):  # grow the changed area by a pixel (filtering seams)
        diff = diff | np.roll(diff, 1, 0) | np.roll(diff, -1, 0) | np.roll(diff, 1, 1) | np.roll(diff, -1, 1)
    aB, aC = b[..., 3], c[..., 3]
    a = np.where(aB >= 0.999, np.where(aC >= aB - 1e-3, 1.0, aC), 1 - (1 - aC) / np.maximum(1 - aB, 1e-4))
    a = np.clip(a, 0, 1)
    col = (c[..., :3] * aC[..., None] - b[..., :3] * aB[..., None] * (1 - a[..., None])) / np.maximum(a[..., None], 1e-4)
    col = np.clip(col, 0, 1)
    a = np.where(diff, a, 0)
    out = np.zeros_like(B); out[..., :3] = (col * 255).round().astype(np.uint8); out[..., 3] = (a * 255).round().astype(np.uint8)
    return out

def load_png(path):
    im = np.array(Image.open(path).convert('RGBA'))
    al = im[..., 3].astype(np.float32)   # drop the faint sky occlusion the shadow catcher leaves everywhere
    im[..., 3] = np.clip((al - 8) * 255.0 / 247.0, 0, 255).astype(np.uint8)
    return im

TILE = 32
def pieces(im):
    """Cut a layer into 32 px tiles, keep the tiles where something changed (at least 10 pixels;
    fewer is render noise) and join neighbouring kept tiles of a row into one piece. A lamp on
    one corner and a band around the pad then store only what changed."""
    a = im[..., 3] > 0
    H, W = a.shape; gh, gw = (H + TILE - 1) // TILE, (W + TILE - 1) // TILE
    pad = np.zeros((gh * TILE, gw * TILE), bool); pad[:H, :W] = a
    g = pad.reshape(gh, TILE, gw, TILE).sum(axis=(1, 3)) >= 24
    keep = np.zeros((gh * TILE, gw * TILE), bool); out = []
    for y in range(gh):
        x = 0
        while x < gw:
            if not g[y, x]: x += 1; continue
            x0 = x
            while x < gw and g[y, x]: x += 1
            X0, Y0, X1, Y1 = x0 * TILE, y * TILE, min(W, x * TILE), min(H, (y + 1) * TILE)
            keep[Y0:Y1, X0:X1] = True
            sub = im[Y0:Y1, X0:X1]; ys, xs = np.nonzero(sub[..., 3] > 0)
            out.append((X0 + xs.min(), Y0 + ys.min(), X0 + xs.max() + 1, Y0 + ys.max() + 1))
    im[..., 3][~keep[:H, :W]] = 0   # (in place) noise outside the kept tiles
    return out

sprites = []
for sid in sorted(os.listdir(RD)):
    mp = os.path.join(RD, sid, 'meta.json')
    if not os.path.exists(mp): continue
    m = json.load(open(mp))
    sid_l = sid if '@' in sid else sid + '@1'
    name, lvl = sid_l.split('@')
    for key, (px, py) in m['pivots'].items():
        var, fr = map(int, key.split('_'))
        im = load_png(os.path.join(RD, sid, key + '.png'))
        if lvl != '1':  # levels above 1 and the colour band are stored as layers over level 1
            bp = os.path.join(RD, f'{name}@1', key + '.png')
            if not os.path.exists(bp): raise SystemExit(f'{sid}: level 1 missing for the overlay')
            B = load_png(bp)
            if B.shape != im.shape: raise SystemExit(f'{sid}: canvas differs from level 1')
            im = overlay(B, im)
            boxes = pieces(im) or [(0, 0, 1, 1)]   # nothing changed: a 1-pixel entry keeps the level known
        else:
            ys, xs = np.nonzero(im[..., 3] > 0)
            boxes = [(xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)]
        for (x0, y0, x1, y1) in boxes:
            sprites.append(dict(id=sid_l, var=var, frame=fr, frames=m['frames'], img=im[y0:y1, x0:x1], px=px - x0, py=py - y0, ppu=m['ppu']))

# Each model id gets its own pages (the game loads a page the first time it is needed, so a
# colony that only uses a few levels only loads those). Shelf packing, tallest first; the page
# width is the power of two that wastes the least.
def shelf(group, W):  # square W x W pages
    pages = []; cur = None
    def new_page():
        p = dict(w=W, x=PAD, y=PAD, shelf=0, items=[]); pages.append(p); return p
    cur = new_page()
    for s in group:
        h, w = s['img'].shape[:2]
        if w + 2 * PAD > W or h + 2 * PAD > W: return None
        if cur['x'] + w + PAD > W: cur['x'] = PAD; cur['y'] += cur['shelf'] + PAD; cur['shelf'] = 0
        if cur['y'] + h + PAD > W: cur = new_page()
        cur['items'].append((s, cur['x'], cur['y']))
        cur['x'] += w + PAD; cur['shelf'] = max(cur['shelf'], h)
    for p in pages:
        used = p['y'] + p['shelf'] + PAD; p['h'] = 64
        while p['h'] < used: p['h'] *= 2
    return pages

def skyline(items, W):
    """Bottom-left skyline packing into W x W pages; returns [(page, x, y)] in item order."""
    pages = []; out = [None] * len(items)
    order = sorted(range(len(items)), key=lambda i: (-items[i][1], -items[i][0]))
    def new(): pages.append([(0, 0, W)]); return len(pages) - 1   # segments (x, y, width)
    cur = new()
    for i in order:
        w, h = items[i][0] + PAD, items[i][1] + PAD
        placed = False
        for pg in range(max(0, len(pages) - 3), len(pages)):   # try the last few pages
            sky = pages[pg]; best = None
            for k in range(len(sky)):
                x = sky[k][0]
                if x + w > W: break
                y = 0; ww = 0; j = k
                while ww < w: y = max(y, sky[j][1]); ww += sky[j][2]; j += 1
                if y + h <= W and (best is None or y < best[1] or (y == best[1] and x < best[0])): best = (x, y, k)
            if best:
                x, y, k = best
                new_sky = sky[:k] + [(x, y + h, w)]
                rest = x + w; j = k
                while j < len(sky) and sky[j][0] + sky[j][2] <= rest: j += 1
                if j < len(sky) and sky[j][0] < rest: new_sky.append((rest, sky[j][1], sky[j][0] + sky[j][2] - rest)); j += 1
                new_sky += sky[j:]
                merged = []
                for seg in new_sky:
                    if merged and merged[-1][1] == seg[1]: merged[-1] = (merged[-1][0], seg[1], merged[-1][2] + seg[2])
                    else: merged.append(seg)
                pages[pg] = merged; out[i] = (pg, x + PAD // 2, y + PAD // 2); placed = True; break
        if not placed:
            pg = new(); pages[pg] = [(w, h, W - w), ] if w < W else [(0, h, W)]
            pages[pg] = [(0, h, w)] + ([(w, 0, W - w)] if w < W else [])
            out[i] = (pg, PAD // 2, PAD // 2)
    return out, len(pages), pages

# All sprites share 2048 x 2048 pages (the last one shrinks to the smallest square that holds it).
items = [(s['img'].shape[1], s['img'].shape[0]) for s in sprites]
place, npg, sk = skyline(items, PAGE)
pages = []
for pg in range(npg):
    used = max(y for (_, y, _) in sk[pg]); W = PAGE
    if pg == npg - 1:
        right = max((place[i][1] + items[i][0] for i in range(len(items)) if place[i][0] == pg), default=0)
        while W // 2 >= max(used, right) + PAD and W > 256: W //= 2
    pages.append(dict(w=W, h=W, img=np.zeros((W, W, 4), np.uint8)))
for s, (pg, x, y) in zip(sprites, place):
    h, w = s['img'].shape[:2]; pages[pg]['img'][y:y + h, x:x + w] = s['img']
    s['page'] = pg; s['x'] = x; s['y'] = y

def dds_with_mips(img):
    """DXT5 DDS with the full mip chain down to 1x1 (square pages)."""
    levels = []; im = Image.fromarray(bleed(img))
    while True:
        w, h = im.size
        enc = im if w >= 4 else im.resize((4, 4), Image.NEAREST)   # 2x2 and 1x1 still take one 4x4 block
        b = io.BytesIO(); enc.save(b, format='DDS', pixel_format='DXT5'); data = b.getvalue()
        if not levels: header = bytearray(data[:128])
        levels.append(data[128:])
        if w == 1: break
        a = np.array(im).astype(np.float32)
        a = (a[0::2, 0::2] + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2]) / 4  # box filter
        im = Image.fromarray(a.round().astype(np.uint8))
    n = len(levels)
    struct.pack_into('<I', header, 8, (struct.unpack_from('<I', header, 8)[0] & ~0x8) | 0x80000 | 0x20000)  # LINEARSIZE, MIPMAPCOUNT
    struct.pack_into('<I', header, 20, len(levels[0]))
    struct.pack_into('<I', header, 28, n)
    struct.pack_into('<I', header, 108, struct.unpack_from('<I', header, 108)[0] | 0x400008)  # COMPLEX | MIPMAP
    return bytes(header) + b''.join(levels)

os.makedirs(OD, exist_ok=True)
import glob
for old in glob.glob(os.path.join(OD, 'sprites_*.dds')): os.remove(old)   # pages of an earlier pack
names = []
for i, p in enumerate(pages):
    nm = f'sprites_{i}.dds'; names.append(nm)
    open(os.path.join(OD, nm), 'wb').write(dds_with_mips(p['img']))

with open(os.path.join(OD, 'sprites.cpa'), 'wb') as f:
    f.write(b'CPSA'); f.write(struct.pack('<IfII', 2, sprites[0]['ppu'], len(names), len(sprites)))
    for i, nm in enumerate(names):
        f.write(struct.pack('<HHH', pages[i]['w'], pages[i]['h'], len(nm))); f.write(nm.encode())
    for s in sorted(sprites, key=lambda s: (s['id'], s['var'], s['frame'], s['page'])):
        k = s['id'].encode(); h, w = s['img'].shape[:2]
        f.write(struct.pack('<B', len(k))); f.write(k)
        f.write(struct.pack('<BBBHHHHHff', s['var'], s['frame'], s['frames'], s['page'], s['x'], s['y'], w, h, s['px'], s['py']))
tot = sum(os.path.getsize(os.path.join(OD, n)) for n in names)
print(f"{len(sprites)} sprites on {len(pages)} pages, {tot / 1e6:.1f} MB")
