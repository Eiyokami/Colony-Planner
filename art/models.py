"""Colony Planner building and vehicle models, v2: weathered, geodesic, 10 levels each.
Every builder takes (variant, level). Variant = centre-row parity for rectangular footprints."""
import math, random
from kit import *

def tube(x0, y0, x1, y1, z, r=0.13, m='w_steel'):
    dx, dy = x1 - x0, y1 - y0; L = math.hypot(dx, dy)
    hcyl((x0 + x1) / 2, (y0 + y1) / 2, z, r, L, m, rot=math.atan2(dy, dx), seg=16)
    for t in (0.2, 0.8): hcyl(x0 + dx * t, y0 + dy * t, z, r * 1.15, 0.05, 'w_gun', rot=math.atan2(dy, dx), seg=16)

def crates(x, y, z, n, seed):
    rnd = random.Random(seed)
    for k in range(n):
        box(x + rnd.uniform(-0.25, 0.25), y + rnd.uniform(-0.25, 0.25), z + (0.2 if k >= 3 else 0), 0.2, 0.2, 0.18,
            rnd.choice(['w_orange', 'w_steel_dk', 'w_blue']), rot=rnd.uniform(0, 1), bev=0.01)

def base(tiles, L, seed):
    pad(tiles); wear_decals(tiles, seed); tier_band(tiles, L)

def corners_of(tiles):
    xs = [ax2xy(q, r) for q, r in tiles]
    far = sorted(xs, key=lambda p: -math.hypot(*p))
    return far

# ------------------------------------------------------------------ Warehouse 5x3: a field of geodesic domes
def warehouse(var, L):
    tiles = rect_footprint(5, 3, var); base(tiles, L, 11)
    z = 0.13; pos = {}
    for k, (q, r) in enumerate(tiles): pos[(k % 5, k // 5)] = ax2xy(q, r)
    big = {(1, 1), (3, 1)}
    lift = 0.0  # levels add parts; the domes keep their size so a level's layer stays small
    for (i, j), (x, y) in pos.items():
        if (i, j) in big: continue
        geodome(x, y, z + 0.05, 0.58 + lift * 0.5, seed=i * 7 + j, sub=2)
    for (i, j) in big:
        x, y = pos[(i, j)]
        cyl(x, y, z, 0.95, 0.18 + lift, 'w_gun', seg=40)
        geodome(x, y, z + 0.18 + lift, 0.9, seed=40 + i, sub=3)
    # tubes between neighbouring domes
    done = set()
    for (i, j), (x, y) in pos.items():
        for (i2, j2), (x2, y2) in pos.items():
            if (i2, j2) <= (i, j) or math.hypot(x2 - x, y2 - y) > 1.8: continue
            tube(x, y, x2, y2, z + 0.14, 0.1)
    crates(*pos[(0, 2)], z, 4, 1); crates(*pos[(4, 0)], z, 3, 2)
    c = pos[(0, 0)]
    if L >= 2: ac_unit(pos[(2, 0)][0], pos[(2, 0)][1], z + 0.62, 0.4); ac_unit(pos[(2, 2)][0], pos[(2, 2)][1], z + 0.62, 1.1)
    if L >= 3: antenna(pos[(1, 1)][0], pos[(1, 1)][1], z + 1.05 + lift, 0.9)
    if L >= 4:
        for k in ((0, 0), (4, 2), (4, 0), (0, 2)): floodlight(pos[k][0] * 1.08, pos[k][1] * 1.08, z, 1.3)
    if L >= 5: dish(pos[(3, 1)][0], pos[(3, 1)][1], z + 1.05 + lift, 0.32, 35, 0.5)
    if L >= 6:
        for k in ((1, 0), (3, 0), (1, 2), (3, 2)): solar_rack(pos[k][0], pos[k][1], z + 0.58, 0.3, 1)
    if L >= 7:  # container yard with a slewing crane on the far corner
        x, y = pos[(4, 0)]
        for k in range(3): box(x + 0.1, y - 0.15 + k * 0.0, z + k * 0.2, 0.55, 0.26, 0.2, ['w_blue', 'w_orange', 'w_steel_dk'][k], rot=0.3, bev=0.01)
        cx, cy = pos[(4, 1)]
        cyl(cx + 0.45, cy, z, 0.12, 1.3, 'w_orange', seg=12)
        o = box(0, 0, 0, 1.4, 0.1, 0.1, 'w_orange', bev=0.01); o.rotation_euler = (0, math.radians(-15), 2.4); o.location = (cx + 0.45 - 0.45, cy + 0.4, z + 1.45)
        box(cx + 0.45, cy, z + 1.3, 0.3, 0.3, 0.2, 'w_gun')
    if L >= 8: dish(pos[(1, 1)][0] + 0.35, pos[(1, 1)][1] - 0.2, z + 0.9 + lift, 0.22, 50, 2.2); crates(*pos[(2, 2)], z, 5, 3)
    if L >= 9:
        for k in big: geodome(pos[k][0], pos[k][1], z + 0.95 + lift * 1.6, 0.32, seed=90 + k[0], sub=2, panel_mix=(('glass_dk', 0.8), ('w_panel', 0.2)))
    if L >= 10:
        cyl(c[0], c[1] + 0.0, z, 0.05, 2.2, 'tier10', seg=8, bev=0); sphere(c[0], c[1], z + 2.2, 0.08, 'lamp', half=False, seg=10)
    return tiles

# ------------------------------------------------------------------ Living quarters: 7-hex flower
def living_quarters(var, L):
    tiles = [(0, 0), (1, 0), (-1, 0), (0, 1), (-1, 1), (0, -1), (1, -1)]; base(tiles, L, 21)
    z = 0.13
    cyl(0, 0, z, 2.35, 0.12, 'w_gun', seg=64)
    hazard_ring(0, 0, z + 0.12, 2.35, 0.14)
    cyl(0, 0, z + 0.12, 2.15, 0.03, 'concrete', seg=64, bev=0)
    torus(0, 0, z + 0.45, 1.6, 0.16, 'w_steel')
    nmod = 6
    for k in range(nmod):  # habitat pods: short cylinders with geodesic roofs
        a = math.radians(30 + 60 * k); x, y = math.cos(a) * 1.72, math.sin(a) * 1.72
        cyl(x, y, z + 0.12, 0.42, 0.42, 'w_blue', seg=24)
        cyl(x, y, z + 0.3, 0.43, 0.07, 'window', seg=24, bev=0)
        geodome(x, y, z + 0.54, 0.4, seed=k, sub=2, squash=0.8)
        if L >= 6: solar_rack(x, y, z + 0.82, a, 1)
        elif L >= 2 and k % 2 == 0: ac_unit(x, y, z + 0.82, a)
    for k in range(6):
        a = math.radians(60 * k)
        hcyl(math.cos(a) * 0.95, math.sin(a) * 0.95, z + 0.7, 0.09, 1.2, 'w_steel_dk', rot=a, seg=12)
    th = 0.75
    cyl(0, 0, z + 0.12, 1.0, 0.5, 'w_steel_dk', seg=48)
    cyl(0, 0, z + 0.62, 0.82, 0.12, 'w_blue', seg=48)
    cyl(0, 0, z + 0.74, 0.72, th, 'w_steel', seg=48)
    rows = 1 if L < 7 else 2
    for rr in range(rows):
        for k in range(12):
            a = math.radians(30 * k + 15 * rr)
            box(math.cos(a) * 0.72, math.sin(a) * 0.72, z + 0.92 + rr * 0.35, 0.04, 0.16, 0.22, 'window', rot=a, bev=0)
    top = z + 0.74 + th
    cyl(0, 0, top, 0.78, 0.1, 'w_blue', seg=48)
    geodome(0, 0, top + 0.1, 0.7, seed=99, sub=3, panel_mix=(('w_panel', 0.5), ('glass_dk', 0.42), ('w_rust', 0.08)))
    if L >= 3: antenna(0, 0, top + 0.75, 0.7)
    if L >= 4:
        for k in range(3):
            a = math.radians(90 + 120 * k); floodlight(math.cos(a) * 2.25, math.sin(a) * 2.25, z + 0.12, 1.2)
    if L >= 5: dish(math.cos(math.radians(330)) * 1.72, math.sin(math.radians(330)) * 1.72, z + 0.85, 0.28, 40, 0.7)
    if L >= 8:  # garden domes between the pods
        for k in range(0, 6, 2):
            a = math.radians(60 * k); x, y = math.cos(a) * 1.95, math.sin(a) * 1.95
            geodome(x, y, z + 0.15, 0.3, seed=50 + k, sub=2, panel_mix=(('glass_dk', 0.85), ('w_panel', 0.15)))
    if L >= 9:  # observation ring around the tower
        torus(0, 0, top - 0.15, 0.95, 0.07, 'w_steel'); cyl(0, 0, top - 0.2, 0.95, 0.04, 'w_gun', seg=48, bev=0)
    if L >= 10: cyl(0, 0, top + 1.4, 0.06, 0.12, 'tier10', seg=8, bev=0); sphere(0, 0, top + 1.6, 0.09, 'lamp', half=False, seg=10)
    return tiles

# ------------------------------------------------------------------ Water tanks: 5-hex cluster
def tank2(cx, cy, z0, r, h, L, seed):
    cyl(cx, cy, z0, r * 1.08, 0.18, 'w_gun')
    cyl(cx, cy, z0 + 0.18, r, h, 'w_corr', seg=40)
    cyl(cx, cy, z0 + 0.18 + h * 0.62, r * 1.03, 0.2, 'w_blue')
    if L >= 6: cyl(cx, cy, z0 + 0.18 + h * 0.3, r * 1.03, 0.12, 'w_blue')
    cyl(cx, cy, z0 + 0.18 + h, r * 1.04, 0.07, 'w_gun')
    geodome(cx, cy, z0 + 0.25 + h, r * 0.98, seed=seed, sub=2, squash=0.45, strut='w_steel_dk',
            panel_mix=(('w_blue', 0.7), ('w_panel', 0.2), ('w_rust', 0.1)))
    a = math.radians(225); lx, ly = cx + math.cos(a) * r * 1.04, cy + math.sin(a) * r * 1.04
    for s in (-0.06, 0.06): box(lx + s * math.sin(a), ly - s * math.cos(a), z0 + 0.18, 0.02, 0.02, h + 0.1, 'yellow', bev=0)
    if L >= 3: torus(cx, cy, z0 + 0.18 + h - 0.02, r * 1.1, 0.025, 'yellow')  # catwalk railing

def water_tanks(var, L):
    tiles = [(0, 0), (1, 0), (-1, 0), (0, 1), (-1, 1)]; base(tiles, L, 31)
    z = 0.13; g = 1.0
    for k, (q, r) in enumerate(tiles):
        x, y = ax2xy(q, r)
        hazard_ring(x, y, z, 0.86, 0.07)
        tank2(x, y, z + 0.02, 0.62, (1.7 if k == 0 else 1.35) * g, L, k)
    if L >= 2:
        cx, cy = ax2xy(0, 0)
        for q, r in tiles[1:]:
            x, y = ax2xy(q, r); tube(cx, cy, x, y, z + 0.32, 0.08, 'w_blue')
    if L >= 4:
        for q, r in ((1, 0), (-1, 1)): x, y = ax2xy(q, r); floodlight(x * 1.5, y * 1.5 - 0.2, z, 1.2)
    if L >= 5:  # pump house
        x, y = ax2xy(1, 0); box(x + 0.25, y + 0.7, z, 0.5, 0.35, 0.35, 'w_steel_dk', bev=0.02); ac_unit(x + 0.25, y + 0.7, z + 0.35)
    if L >= 7:  # catwalk bridges between the tank tops
        cx, cy = ax2xy(0, 0); top = z + 0.2 + 1.35 * g
        for q, r in tiles[1:]:
            x, y = ax2xy(q, r); a = math.atan2(y - cy, x - cx); Ln = math.hypot(x - cx, y - cy)
            box((x + cx) / 2, (y + cy) / 2, top, Ln - 1.0, 0.12, 0.03, 'w_gun', rot=a, bev=0)
    if L >= 8: antenna(*ax2xy(-1, 0), z + 0.3 + 1.35 * g + 0.25, 0.7)
    if L >= 9: dish(*ax2xy(0, 1), z + 0.3 + 1.35 * g + 0.2, 0.25, 45, 1.0)
    if L >= 10: cyl(0, 0, z + 0.4 + 1.7 * g, 0.05, 0.9, 'tier10', seg=8, bev=0); sphere(0, 0, z + 1.3 + 1.7 * g, 0.08, 'lamp', half=False, seg=10)
    return tiles

# ------------------------------------------------------------------ Transport truck (faces +X)
def transport(var, L):
    s = 1.35  # vehicles read better a bit larger than life
    def B(x, y, z, sx, sy, sz, m, bev=0.02): return box(x * s, y * s, z * s, sx * s, sy * s, sz * s, m, bev=bev * s)
    axles = (-0.42, 0.0, 0.42)
    for ax in axles:
        for sy in (-0.25, 0.25):
            hcyl(ax * s, sy * s, 0.13 * s, 0.13 * s, 0.1 * s, 'rubber', rot=math.radians(90), seg=20)
            hcyl(ax * s, sy * 1.18 * s, 0.13 * s, 0.07 * s, 0.02 * s, 'w_steel_dk', rot=math.radians(90), seg=12)
    B(0, 0, 0.12, 1.3, 0.44, 0.08, 'w_gun')
    B(0.47, 0, 0.2, 0.36, 0.5, 0.34, 'w_blue', 0.05)
    B(0.655, 0, 0.33, 0.02, 0.4, 0.13, 'glass_dk', 0)
    B(0.47, 0, 0.54, 0.3, 0.44, 0.03, 'w_gun')
    for sy in (0.18, -0.18): sphere(0.655 * s, sy * s, 0.26 * s, 0.03 * s, 'lamp', half=False, seg=8)
    cl = 0.8 + (0.12 if L >= 4 else 0)
    B(-0.2, 0, 0.2, 0.86 + (0.1 if L >= 4 else 0), 0.54, 0.06, 'w_steel_dk')
    B(-0.2, 0, 0.26, cl, 0.48, 0.3 + (0.06 if L >= 4 else 0), 'w_corr', 0.03)
    for k in range(4): B(-0.53 + k * 0.22, 0, 0.26, 0.03, 0.5, 0.31 + (0.06 if L >= 4 else 0), 'w_blue', 0)
    B(-0.64, 0, 0.2, 0.04, 0.5, 0.06, 'hazard', 0)
    if L >= 2: B(0.47, 0, 0.57, 0.08, 0.4, 0.03, 'lamp', 0)                      # roof light bar
    if L >= 3:
        for sy in (0.27, -0.27): B(0.47, sy, 0.22, 0.3, 0.02, 0.18, 'w_steel', 0)  # side armour
    if L >= 5: cyl(0.35 * s, -0.15 * s, 0.57 * s, 0.012 * s, 0.35 * s, 'w_steel_dk', seg=6, bev=0)
    if L >= 6:
        for sy in (0.27, -0.27): B(0.05, sy, 0.27, 0.22, 0.04, 0.1, 'w_orange', 0.01)  # tool boxes
    if L >= 7:
        for sy in (0.25, -0.25): B(-0.2, sy, 0.2, 0.9, 0.012, 0.05, f'tier{L}', 0)
    if L >= 8: sphere(-0.2 * s, 0, (0.62 if L >= 4 else 0.56) * s, 0.05 * s, 'lamp', half=False, seg=10)
    if L >= 9: geodome(0.47 * s, 0, 0.57 * s, 0.16 * s, seed=3, sub=1, panel_mix=(('glass_dk', 0.7), ('w_panel', 0.3)), frame_w=0.012)
    if L >= 10: B(0.47, 0, 0.2, 0.37, 0.505, 0.03, 'tier10', 0)

REGISTRY = {}
for L in range(1, 11):
    REGISTRY[f'warehouse@{L}'] = (warehouse, 2, 12)
    REGISTRY[f'living_quarters@{L}'] = (living_quarters, 1, 12)
    REGISTRY[f'water_tanks@{L}'] = (water_tanks, 1, 12)
    REGISTRY[f'transport@{L}'] = (transport, 1, 24)

# ======================================================================= the other buildings
def rect_pos(w, h, var):
    tiles = rect_footprint(w, h, var)
    return tiles, {(k % w, k // w): ax2xy(q, r) for k, (q, r) in enumerate(tiles)}

def extras(L, roofs, corners, top, seed=0):
    """Shared level steps: each level adds visible kit to the building."""
    rnd = random.Random(seed)
    if L >= 2:
        for (x, y, z) in roofs[:2]: ac_unit(x, y, z, rnd.uniform(0, 3))
    if L >= 3: antenna(top[0] + 0.25, top[1], top[2], 0.8)
    if L >= 4:
        for (x, y) in corners[:3]: floodlight(x, y, 0.13, 1.2)
    if L >= 5 and len(roofs) > 2: dish(*roofs[2], 0.26, 40, rnd.uniform(0, 3))
    if L >= 6:
        for (x, y, z) in roofs[3:5]: solar_rack(x, y, z, rnd.uniform(0, 3), 1)
    if L >= 8 and len(roofs) > 5: dish(*roofs[5], 0.2, 55, rnd.uniform(0, 3))
    if L >= 9: geodome(top[0] - 0.2, top[1], top[2] - 0.02, 0.28, seed=77, sub=2, panel_mix=(('glass_dk', 0.8), ('w_panel', 0.2)))
    if L >= 10: cyl(top[0], top[1] - 0.25, top[2], 0.05, 1.0, 'tier10', seg=8, bev=0); sphere(top[0], top[1] - 0.25, top[2] + 1.0, 0.08, 'lamp', half=False, seg=10)

def far_corners(pos):
    pts = list(pos.values()); cx = sum(p[0] for p in pts) / len(pts); cy = sum(p[1] for p in pts) / len(pts)
    pts.sort(key=lambda p: -math.hypot(p[0] - cx, p[1] - cy))
    return [(cx + (p[0] - cx) * 1.12, cy + (p[1] - cy) * 1.12) for p in pts[:4]]

def hall(x, y, z, sx, sy, h, wall='w_steel', roof='w_gun', a=0, windows=True):
    box(x, y, z, sx, sy, h, wall, rot=a, bev=0.03)
    box(x, y, z + h, sx * 0.94, sy * 0.94, 0.06, roof, rot=a)
    if windows:
        ca, sa = math.cos(a), math.sin(a)
        for k in range(int(sx / 0.3)):
            t = -sx / 2 + 0.15 + k * 0.3
            box(x + ca * t + sa * sy / 2, y + sa * t - ca * sy / 2, z + h * 0.6, 0.12, 0.02, 0.1, 'window', rot=a, bev=0)

def stack(x, y, z, r, h, band='w_orange'):
    cyl(x, y, z, r * 1.25, 0.2, 'w_gun')
    cyl(x, y, z, r, h, 'w_steel_dk', seg=20)
    for k in range(2): cyl(x, y, z + h * (0.55 + 0.25 * k), r * 1.05, 0.1, band, seg=20)
    cyl(x, y, z + h - 0.02, r * 0.8, 0.03, 'rubber', seg=16, bev=0)
    hotspot('smoke', x, y, z + h)

def silo(x, y, z, r, h, dome_mat='w_orange', seed=0):
    cyl(x, y, z, r * 1.05, 0.12, 'w_gun')
    cyl(x, y, z + 0.12, r, h, 'w_corr', seg=32)
    cyl(x, y, z + 0.12 + h * 0.8, r * 1.02, 0.1, 'w_blue')
    geodome(x, y, z + 0.12 + h, r * 0.98, seed=seed, sub=2, squash=0.7, strut='w_steel_dk', panel_mix=((dome_mat, 0.75), ('w_rust', 0.15), ('w_panel', 0.1)))

def ore_processor(var, L):
    tiles, pos = rect_pos(3, 3, var); base(tiles, L, 41); z = 0.13; g = 1.0
    x, y = pos[(1, 1)]
    cyl(x, y, z, 0.95, 0.25, 'w_gun', seg=40)
    cyl(x, y, z + 0.25, 0.8, 1.0 * g, 'w_rust', seg=32)                                   # smelter
    cyl(x, y, z + 0.25 + 0.55 * g, 0.83, 0.12, 'w_orange', seg=32)
    geodome(x, y, z + 0.25 + 1.0 * g, 0.8, seed=5, sub=2, squash=0.55, strut='w_steel_dk', panel_mix=(('w_rust', 0.5), ('w_steel_dk', 0.4), ('w_orange', 0.1)))
    for k in ((0, 0), (2, 0)): stack(*pos[k], z, 0.18, 2.2 * g, 'w_orange')
    for k in ((0, 2), (2, 2), (0, 1)): silo(*pos[k], z, 0.42, 1.0 * g, 'w_steel', seed=k[0] * 3 + k[1])
    hall(*pos[(2, 1)], z, 0.9, 0.8, 0.6, 'w_steel_dk', a=0.0)
    hall(*pos[(1, 2)], z, 0.9, 0.7, 0.5, 'w_blue')
    x2, y2 = pos[(1, 0)]; box(x2, y2, z, 0.7, 0.7, 0.35, 'w_gun')                         # ore hopper
    o = box(0, 0, 0, 0.9, 0.15, 0.05, 'w_steel_dk', bev=0); o.rotation_euler = (0, math.radians(-25), -1.57); o.location = (x2, y2 - 0.35, z + 0.55)
    if L >= 7: stack(pos[(2, 1)][0] + 0.25, pos[(2, 1)][1], z + 0.6, 0.14, 1.5, 'w_orange')
    roofs = [(pos[(2, 1)][0], pos[(2, 1)][1], z + 0.66), (pos[(1, 2)][0], pos[(1, 2)][1], z + 0.56), (pos[(2, 1)][0] - 0.2, pos[(2, 1)][1] + 0.2, z + 0.66),
             (pos[(1, 2)][0] + 0.2, pos[(1, 2)][1], z + 0.56), (pos[(1, 0)][0], pos[(1, 0)][1], z + 0.35), (pos[(1, 2)][0] - 0.2, pos[(1, 2)][1], z + 0.56)]
    extras(L, roofs, far_corners(pos), (x, y, z + 0.25 + 1.0 * g + 0.45), 41)
    return tiles

def greenhouse(var, L):
    tiles, pos = rect_pos(4, 2, var); base(tiles, L, 51); z = 0.13
    xs = [p[0] for p in pos.values()]; ys = [p[1] for p in pos.values()]
    cx, cy = sum(xs) / len(xs), sum(ys) / len(ys); length = max(xs) - min(xs) + 1.2
    for k, off in enumerate((0.5, -0.5)):  # two vaults: triangulated glass tunnels on a footing
        box(cx, cy + off, z, length, 0.85, 0.12, 'w_gun')
        box(cx, cy + off, z + 0.12, length - 0.1, 0.75, 0.05, 'asphalt', bev=0)
        for t in range(int(length / 0.35)):   # plant beds
            box(cx - length / 2 + 0.25 + t * 0.35, cy + off, z + 0.17, 0.25, 0.6, 0.07, 'w_rust', bev=0)
            sphere(cx - length / 2 + 0.25 + t * 0.35, cy + off, z + 0.22, 0.12, 'plant', half=True, seg=8)
        o = hcyl(0, 0, 0, 0.42, length - 0.1, 'glass_gh', seg=8)
        o.location = (cx, cy + off, z + 0.17); o.scale = (1, 1, 1)
        w = o.copy(); w.data = o.data.copy(); link(w); w.data.materials.clear(); w.data.materials.append(mat('w_blue'))
        wm = w.modifiers.new('wf', 'WIREFRAME'); wm.thickness = 0.025
        for e in (-1, 1): hcyl(cx + e * (length / 2 - 0.05), cy + off, z + 0.17, 0.44, 0.06, 'w_steel_dk', seg=8)
    hall(*pos[(0, 0)], z, 0.5, 0.4, 0.55, 'w_white', a=0)                                # pump room
    roofs = [(pos[(0, 0)][0], pos[(0, 0)][1], z + 0.61), (cx + 0.6, cy + 0.5, z + 0.6), (cx - 0.6, cy - 0.5, z + 0.6), (cx, cy + 0.5, z + 0.6), (cx, cy - 0.5, z + 0.6), (cx + 1.0, cy - 0.5, z + 0.6)]
    if L >= 7:
        for e in (-1, 1): silo(cx + e * (length / 2 + 0.2), cy + 1.15, z, 0.22, 0.6, 'w_blue', seed=e + 5)
    extras(L, roofs, far_corners(pos), (pos[(0, 0)][0], pos[(0, 0)][1], z + 0.61), 51)
    return tiles

def food_storage(var, L):
    tiles, pos = rect_pos(3, 2, var); base(tiles, L, 61); z = 0.13; g = 1.0
    for k, (i, j) in enumerate(sorted(pos)):
        if (i, j) == (2, 1): continue
        silo(*pos[(i, j)], z, 0.5, 1.15 * g, 'w_orange', seed=k)
    x, y = pos[(2, 1)]; hall(x, y, z, 0.95, 0.8, 0.55, 'w_white')
    for (i, j) in ((0, 0), (1, 0), (2, 0)):
        if (i, j + 1) in pos: tube(*pos[(i, j)], *pos[(i, j + 1)], z + 0.9 * g, 0.06, 'w_steel')
    roofs = [(x, y, z + 0.61), (x + 0.25, y, z + 0.61), (x - 0.25, y + 0.2, z + 0.61), (x, y - 0.2, z + 0.61), (x - 0.2, y - 0.2, z + 0.61), (x + 0.2, y + 0.2, z + 0.61)]
    if L >= 7: silo(pos[(2, 1)][0] + 0.75, pos[(2, 1)][1] - 0.4, z, 0.3, 0.8 * g, 'w_orange', seed=33)
    extras(L, roofs, far_corners(pos), (pos[(1, 0)][0], pos[(1, 0)][1], z + 0.12 + 1.15 * g + 0.36), 61)
    return tiles

def university(var, L):
    tiles, pos = rect_pos(3, 3, var); base(tiles, L, 71); z = 0.13
    x, y = pos[(1, 1)]
    cyl(x, y, z, 0.6, 1.2, 'w_white', seg=32); cyl(x, y, z + 0.6, 0.62, 0.12, 'w_blue', seg=32)  # observatory tower
    o = sphere(x, y, z + 1.2, 0.6, 'w_steel', seg=32)
    box(x, y - 0.3, z + 1.45, 0.16, 0.5, 0.3, 'gun', rot=0.4, bev=0)                       # slit
    for k in ((0, 0), (2, 2), (0, 2)): geodome(*pos[k], z, 0.68, seed=k[0] + k[1] * 3, sub=2, panel_mix=(('glass_dk', 0.55), ('w_panel', 0.35), ('w_rust', 0.1)))
    for k in ((2, 0), (1, 0), (2, 1), (0, 1), (1, 2)):
        hall(*pos[k], z, 0.75, 0.7, 0.7 if k != (2, 0) else 0.95, 'w_white', 'w_blue')
    for k in ((0, 0), (2, 2), (0, 2)):
        for k2 in ((1, 1),): tube(*pos[k], *pos[k2], z + 0.18, 0.09)
    roofs = [(*pos[(1, 0)], z + 0.76), (*pos[(2, 1)], z + 0.76), (*pos[(0, 1)], z + 0.76), (*pos[(1, 2)], z + 0.76), (pos[(2, 1)][0] + 0.15, pos[(2, 1)][1] + 0.1, z + 0.76), (*pos[(2, 0)], z + 1.01)]
    if L >= 7: geodome(pos[(2, 0)][0] + 0.75, pos[(2, 0)][1], z, 0.4, seed=8, sub=2)
    extras(L, roofs, far_corners(pos), (pos[(2, 0)][0], pos[(2, 0)][1], z + 1.01), 71)
    return tiles

def water_pump(var, L):
    tiles = [(0, 0), (1, 0), (0, 1)]; base(tiles, L, 81); z = 0.13
    P = [ax2xy(q, r) for q, r in tiles]
    hall(*P[0], z, 0.8, 0.7, 0.75, 'w_steel', 'w_blue')                                     # pump house
    stack(P[0][0] + 0.25, P[0][1] + 0.2, z + 0.75, 0.07, 0.45)
    cyl(*P[1], z, 0.5, 0.85, 'w_blue', seg=28); geodome(*P[1], z + 0.85, 0.5, seed=1, sub=2, squash=0.4, strut='w_steel_dk', panel_mix=(('w_blue', 0.7), ('w_panel', 0.3)))
    x, y = P[2]                                                                             # pump jack
    box(x - 0.3, y, z, 0.25, 0.3, 0.2, 'w_gun')
    for s in (-0.12, 0.12): box(x, y + s, z, 0.06, 0.06, 0.85, 'yellow', bev=0)
    o = box(0, 0, 0, 1.0, 0.12, 0.12, 'yellow', bev=0.01); o.rotation_euler = (0, math.radians(12), 0); o.location = (x, y, z + 0.9)
    box(x + 0.48, y, z + 0.6, 0.12, 0.16, 0.4, 'w_steel_dk')
    cyl(x + 0.5, y, z, 0.04, 0.6, 'w_steel', seg=8, bev=0)
    tube(*P[0], *P[1], z + 0.25, 0.07, 'w_blue')
    roofs = [(*P[0], z + 0.81), (P[0][0] - 0.2, P[0][1] - 0.15, z + 0.81), (P[0][0] + 0.15, P[0][1] - 0.15, z + 0.81), (P[1][0], P[1][1], z + 1.1), (P[0][0] - 0.2, P[0][1] + 0.2, z + 0.81), (P[1][0] + 0.2, P[1][1], z + 1.05)]
    if L >= 7: cyl(P[1][0] + 0.55, P[1][1] + 0.5, z, 0.22, 0.6, 'w_blue', seg=20)
    extras(L, roofs, [(p[0] * 1.6, p[1] * 1.6 - 0.2) for p in P], (P[0][0], P[0][1], z + 0.81), 81)
    return tiles

def ice_boiler(var, L):
    tiles = [(0, 0), (1, 0), (0, 1)]; base(tiles, L, 91); z = 0.13
    P = [ax2xy(q, r) for q, r in tiles]
    hall(*P[0], z, 0.85, 0.7, 0.75, 'w_steel_dk', 'w_gun')                                  # heater house
    box(P[0][0], P[0][1] - 0.36, z + 0.3, 0.3, 0.02, 0.2, 'hotvent', bev=0)
    cyl(*P[1], z, 0.48, 1.0, 'w_rust', seg=28)                                              # boiling drum
    cyl(P[1][0], P[1][1], z + 0.5, 0.5, 0.1, 'w_orange', seg=28)
    geodome(*P[1], z + 1.0, 0.48, seed=2, sub=2, squash=0.45, strut='w_steel_dk', panel_mix=(('w_rust', 0.6), ('w_orange', 0.3), ('w_panel', 0.1)))
    hotspot('steam', P[1][0], P[1][1], z + 1.25)
    x, y = P[2]
    cyl(x, y, z, 0.4, 0.65, 'w_blue', seg=24)                                               # condenser coil
    for k in range(5): torus(x, y, z + 0.1 + k * 0.12, 0.42, 0.025, 'w_steel')
    tube(*P[0], *P[1], z + 0.4, 0.07); tube(*P[1], *P[2], z + 0.3, 0.07)
    roofs = [(*P[0], z + 0.81), (P[0][0] + 0.2, P[0][1], z + 0.81), (P[0][0] - 0.2, P[0][1] + 0.15, z + 0.81), (P[2][0], P[2][1], z + 0.65), (P[0][0] - 0.2, P[0][1] - 0.15, z + 0.81), (P[0][0] + 0.2, P[0][1] + 0.2, z + 0.81)]
    if L >= 7: stack(P[0][0] + 0.3, P[0][1] + 0.25, z + 0.75, 0.08, 0.6)
    extras(L, roofs, [(p[0] * 1.6, p[1] * 1.6 - 0.2) for p in P], (P[0][0], P[0][1], z + 0.81), 91)
    return tiles

def water_intake(var, L):
    """1 tile on a small pond: a float with a pump drum, a motor house and a pump jack."""
    tiles = [(0, 0)]; base(tiles, L, 85); z = 0.13
    cyl(-0.22, 0.16, z, 0.3, 0.55, 'w_blue', seg=24)                                          # pump drum
    geodome(-0.22, 0.16, z + 0.55, 0.3, seed=5, sub=2, squash=0.4, strut='w_steel_dk', panel_mix=(('w_blue', 0.7), ('w_panel', 0.3)))
    hall(0.26, -0.2, z, 0.42, 0.36, 0.42, 'w_steel', 'w_blue')                               # motor house
    for s_ in (-0.06, 0.06): box(0.26 + s_, -0.2, z + 0.42, 0.04, 0.04, 0.4, 'yellow', bev=0)  # pump jack post
    o = box(0, 0, 0, 0.75, 0.09, 0.09, 'yellow', bev=0.01); o.rotation_euler = (0, math.radians(10), 0); o.location = (0.3, -0.2, z + 0.84)
    cyl(0.66, -0.2, z, 0.035, 0.78, 'w_steel', seg=8, bev=0)                                  # rod into the water
    tube(-0.22, 0.16, 0.26, -0.2, z + 0.2, 0.06, 'w_blue')
    roofs = [(0.2, -0.28, z + 0.47), (0.36, -0.1, z + 0.47), (-0.3, 0.12, z + 0.85), (-0.15, 0.25, z + 0.8), (0.12, -0.08, z + 0.47), (-0.3, 0.25, z + 0.75)]
    if L >= 7: cyl(0.3, 0.38, z, 0.14, 0.4, 'w_blue', seg=16)
    extras(L, roofs, [(-0.6, -0.5), (0.65, 0.35), (-0.65, 0.4)], (0.26, -0.2, z + 0.47), 85)
    return tiles

def ice_drill(var, L):
    """1 tile on a small ice patch: a drilling mast over the ice and a heater drum (steam)."""
    tiles = [(0, 0)]; base(tiles, L, 95); z = 0.13
    mx, my = -0.2, -0.12
    for dx, dy in ((-0.13, -0.13), (0.13, -0.13), (-0.13, 0.13), (0.13, 0.13)):             # mast legs
        box(mx + dx, my + dy, z, 0.05, 0.05, 1.35, 'yellow', bev=0)
    for k in range(4):                                                                       # bracing rings
        box(mx, my - 0.13, z + 0.25 + k * 0.3, 0.3, 0.03, 0.03, 'yellow', bev=0); box(mx, my + 0.13, z + 0.25 + k * 0.3, 0.3, 0.03, 0.03, 'yellow', bev=0)
        box(mx - 0.13, my, z + 0.25 + k * 0.3, 0.03, 0.3, 0.03, 'yellow', bev=0); box(mx + 0.13, my, z + 0.25 + k * 0.3, 0.03, 0.3, 0.03, 'yellow', bev=0)
    box(mx, my, z + 1.35, 0.36, 0.36, 0.08, 'w_steel_dk', bev=0.01)                         # crown
    cyl(mx, my, z, 0.05, 1.3, 'w_gun', seg=8, bev=0)                                        # drill string
    box(mx, my, z, 0.3, 0.3, 0.12, 'w_steel_dk')                                              # drill head housing
    cyl(0.3, 0.22, z, 0.26, 0.6, 'w_rust', seg=24)                                            # heater drum
    cyl(0.3, 0.22, z + 0.3, 0.27, 0.07, 'w_orange', seg=24)
    geodome(0.3, 0.22, z + 0.6, 0.26, seed=3, sub=2, squash=0.45, strut='w_steel_dk', panel_mix=(('w_rust', 0.6), ('w_orange', 0.3), ('w_panel', 0.1)))
    hotspot('steam', 0.3, 0.22, z + 0.78)
    box(0.36, -0.32, z, 0.3, 0.22, 0.3, 'w_steel')                                            # control cabin
    box(0.36, -0.43, z + 0.1, 0.16, 0.02, 0.1, 'hotvent', bev=0)
    tube(mx, my, 0.3, 0.22, z + 0.15, 0.05)
    roofs = [(0.36, -0.32, z + 0.32), (0.3, -0.25, z + 0.32), (0.25, 0.2, z + 0.85), (0.4, 0.3, z + 0.8), (0.45, -0.3, z + 0.32), (0.2, 0.3, z + 0.8)]
    if L >= 7: box(-0.55, 0.35, z, 0.25, 0.25, 0.35, 'w_steel_dk')
    extras(L, roofs, [(-0.65, 0.45), (0.65, -0.5), (0.7, 0.45)], (0.36, -0.32, z + 0.32), 95)
    return tiles

# ---- single-level buildings
def solar_array(var, L):
    tiles, pos = rect_pos(3, 2, var); base(tiles, L, 101); z = 0.13
    for (x, y) in pos.values():
        for d in (-0.25, 0.25):
            o = box(0, 0, 0, 1.3, 0.45, 0.03, 'solar', bev=0); o.rotation_euler = (math.radians(28), 0, 0); o.location = (x, y + d, z + 0.35)
            o = box(0, 0, -0.016, 1.34, 0.49, 0.016, 'w_steel_dk', bev=0); o.rotation_euler = (math.radians(28), 0, 0); o.location = (x, y + d, z + 0.35)
            for e in (-0.5, 0.5): cyl(x + e, y + d, z, 0.03, 0.32, 'w_gun', seg=6, bev=0)
    box(*pos[(0, 1)], z, 0.3, 0.25, 0.3, 'w_steel'); return tiles

def battery_bank(var, L):
    tiles = [(0, 0), (1, 0), (0, 1)]; base(tiles, L, 111); z = 0.13
    for k, (q, r) in enumerate(tiles):
        x, y = ax2xy(q, r)
        for d in (-0.2, 0.2):
            box(x, y + d, z, 0.9, 0.32, 0.55, 'w_white', bev=0.02)
            box(x, y + d - 0.165, z + 0.35, 0.6, 0.01, 0.04, 'greenlight', bev=0)
            for t in range(5): box(x - 0.36 + t * 0.18, y + d, z + 0.55, 0.04, 0.3, 0.06, 'w_steel_dk', bev=0)
    return tiles

def combustion_plant(var, L):
    tiles, pos = rect_pos(3, 2, var); base(tiles, L, 121); z = 0.13
    stack(*pos[(2, 0)], z, 0.3, 2.6, 'w_orange')
    hall(*pos[(1, 0)], z, 1.0, 0.9, 1.1, 'w_rust', 'w_gun'); hall(*pos[(1, 1)], z, 1.0, 0.9, 1.0, 'w_rust', 'w_gun')
    box(pos[(1, 1)][0], pos[(1, 1)][1] - 0.46, z, 0.35, 0.02, 0.4, 'hotvent', bev=0)
    for k in ((0, 0), (0, 1), (2, 1)):
        x, y = pos[k]; box(x, y, z, 0.9, 0.8, 0.3, 'w_steel_dk')
        o = sphere(x, y, z + 0.3, 0.38, 'coal', seg=12); o.scale.z = 0.5
    tube(*pos[(2, 0)], *pos[(1, 0)], z + 0.6, 0.12, 'w_steel_dk')
    return tiles

def wind_turbine(var, L):
    tiles = [(0, 0)]; base(tiles, L, 131); z = 0.13
    cyl(0, 0, z, 0.42, 0.22, 'w_gun', seg=24); hazard_ring(0, 0, z + 0.22, 0.42, 0.06)
    cyl(0, 0, z + 0.22, 0.14, 3.1, 'w_white', seg=24, r2=0.075)            # tapered tower
    for hh in (0.5, 0.62): cyl(0, 0, z + 0.22 + hh, 0.135, 0.06, 'redpaint', seg=24, bev=0)
    box(0, 0, z + 0.25, 0.04, 0.16, 0.24, 'w_gun', bev=0)                    # door
    box(-0.05, 0, z + 3.3, 0.55, 0.2, 0.2, 'w_white', bev=0.05)              # nacelle (faces +X)
    box(-0.15, 0, z + 3.5, 0.2, 0.12, 0.03, 'w_steel_dk', bev=0)
    o = sphere(0, 0, 0, 0.1, 'w_white', half=False, seg=16); o.scale.x = 1.4; o.location = (0.25, 0, z + 3.4)  # hub
    hotspot('rotor', 0.32, 0, z + 3.4)
    sphere(-0.25, 0, z + 3.52, 0.03, 'lamp', half=False, seg=8)
    return tiles

def cooling_tower(x, y, z, r, h):
    bm = bmesh.new(); seg = 32; rings = 8; prof = []
    for i in range(rings + 1):
        t = i / rings; rr = r * (1 - 0.35 * math.sin(math.pi * t * 0.9))
        prof.append([bm.verts.new((x + rr * math.cos(2 * math.pi * k / seg), y + rr * math.sin(2 * math.pi * k / seg), z + h * t)) for k in range(seg)])
    for i in range(rings):
        for k in range(seg): bm.faces.new((prof[i][k], prof[i][(k + 1) % seg], prof[i + 1][(k + 1) % seg], prof[i + 1][k]))
    o = mesh_obj('tower', bm, 'w_white'); smooth(o, 80)
    hotspot('steam', x, y, z + h)
    o.modifiers.new('s', 'SOLIDIFY').thickness = 0.04
    cyl(x, y, z, r * 1.02, 0.15, 'w_gun')

def fission_reactor(var, L):
    tiles, pos = rect_pos(3, 3, var); base(tiles, L, 141); z = 0.13
    x, y = pos[(1, 1)]
    cyl(x, y, z, 0.85, 0.5, 'w_steel_dk', seg=40)
    geodome(x, y, z + 0.5, 0.85, seed=9, sub=3, panel_mix=(('w_white', 0.6), ('w_panel', 0.3), ('w_rust', 0.1)))
    cooling_tower(*pos[(0, 0)], z, 0.62, 2.2); cooling_tower(*pos[(2, 0)], z, 0.55, 1.9)
    for k in ((0, 1), (2, 1), (0, 2), (1, 2), (2, 2), (1, 0)): hall(*pos[k], z, 0.8, 0.75, 0.6, 'w_steel', 'w_gun')
    box(pos[(1, 2)][0], pos[(1, 2)][1], z + 0.6, 0.3, 0.3, 0.1, 'hazard', bev=0)
    dish(*pos[(2, 1)], z + 0.6, 0.22, 40, 0.5)
    return tiles

def fusion_reactor(var, L):
    tiles = [(0, 0), (1, 0), (-1, 0), (0, 1), (-1, 1), (0, -1), (1, -1)]; base(tiles, L, 151); z = 0.13
    cyl(0, 0, z, 2.3, 0.15, 'w_gun', seg=64); hazard_ring(0, 0, z + 0.15, 2.3, 0.12)
    torus(0, 0, z + 0.65, 1.45, 0.38, 'w_steel')                                           # tokamak ring
    for k in range(12):
        a = math.radians(30 * k); x, y = math.cos(a) * 1.45, math.sin(a) * 1.45
        o = torus(x, y, z + 0.65, 0.45, 0.08, 'w_blue'); o.rotation_euler = (math.radians(90), 0, a + math.pi / 2)
    for k in range(6):
        a = math.radians(30 + 60 * k); x, y = math.cos(a) * 2.0, math.sin(a) * 2.0
        cyl(x, y, z + 0.15, 0.25, 0.6, 'w_steel_dk', seg=20); cyl(x, y, z + 0.75, 0.26, 0.1, 'yellow', seg=20)
    cyl(0, 0, z + 0.15, 0.6, 1.1, 'w_steel_dk', seg=32); cyl(0, 0, z + 1.25, 0.4, 0.15, 'plasma', seg=32); hotspot('plasma', 0, 0, z + 1.3)
    geodome(0, 0, z + 1.4, 0.45, seed=4, sub=2, panel_mix=(('glass_dk', 0.6), ('w_panel', 0.4)))
    return tiles

def space_launcher(var, L):
    tiles, pos = rect_pos(3, 3, var); base(tiles, L, 161); z = 0.13
    x, y = pos[(1, 1)]
    cyl(x, y, z, 0.95, 0.25, 'w_gun', seg=40); hazard_ring(x, y, z + 0.25, 0.95, 0.1)
    cyl(x, y, z + 0.25, 0.3, 2.6, 'w_white', seg=24)
    for hh in (0.6, 1.8): cyl(x, y, z + 0.25 + hh, 0.31, 0.15, 'redpaint', seg=24)
    o = cyl(x, y, z + 2.85, 0.3, 0.6, 'redpaint', seg=24, r2=0.02)
    for k in range(4):
        a = math.radians(45 + 90 * k); box(x + math.cos(a) * 0.3, y + math.sin(a) * 0.3, z + 0.25, 0.04, 0.25, 0.5, 'w_white', rot=a, bev=0)
    gx, gy = pos[(2, 1)]                                                                   # gantry tower
    for dx in (-0.25, 0.25):
        for dy in (-0.25, 0.25): box(gx + dx, gy + dy, z, 0.06, 0.06, 3.0, 'w_orange', bev=0)
    for hh in range(6): box(gx, gy, z + 0.2 + hh * 0.5, 0.56, 0.56, 0.04, 'w_orange', bev=0)
    box((gx + x) / 2 + 0.1, gy, z + 2.2, abs(gx - x) - 0.3, 0.1, 0.08, 'w_steel_dk', bev=0)
    for k in ((0, 0), (0, 2), (2, 2)): hall(*pos[k], z, 0.8, 0.7, 0.5, 'w_steel', 'w_blue')
    silo(*pos[(2, 0)], z, 0.35, 0.9, 'w_white', seed=3); silo(*pos[(0, 1)], z, 0.35, 0.9, 'w_white', seed=4)
    return tiles

def material_converter(var, L):
    tiles, pos = rect_pos(3, 2, var); base(tiles, L, 171); z = 0.13
    row_halls(pos, z, 0.8, 'w_violet', 'w_gun', skip=((1, 0),))
    x, y = pos[(1, 0)]
    cyl(x, y, z, 0.55, 0.9, 'w_steel_dk', seg=28); torus(x, y, z + 1.0, 0.45, 0.1, 'plasma'); hotspot('plasma', x, y, z + 1.0)
    geodome(x, y, z + 0.9, 0.42, seed=6, sub=2, panel_mix=(('glass_dk', 0.5), ('w_violet', 0.5)))
    return tiles

def parts_depot(var, L):
    tiles, pos = rect_pos(4, 2, var); base(tiles, L, 181); z = 0.13
    xs = [pos[(i, 0)][0] for i in range(4)]; y0 = pos[(0, 0)][1]
    o = hcyl((min(xs) + max(xs)) / 2, y0, z, 0.75, max(xs) - min(xs) + 0.9, 'w_corr', seg=40)   # high-bay hall
    for t in range(5): hcyl(min(xs) - 0.45 + t * (max(xs) - min(xs) + 0.9) / 4, y0, z, 0.78, 0.06, 'w_blue', seg=40)
    box(max(xs) + 0.47, y0, z, 0.04, 0.6, 0.55, 'w_gun', bev=0)
    for i in range(4):                                                                     # yard racks
        x, y = pos[(i, 1)]
        for d in (-0.2, 0.2):
            box(x, y + d, z, 0.8, 0.22, 0.04, 'w_orange', bev=0)
            for hh in (0.25, 0.5): box(x, y + d, z + hh, 0.8, 0.22, 0.03, 'w_orange', bev=0)
            crates(x, y + d, z + 0.04, 3, i * 2 + (d > 0))
    return tiles

def row_halls(pos, z, h, wall, roof, skip=()):
    rows = {}
    for (i, j), p in pos.items():
        if (i, j) not in skip: rows.setdefault(j, []).append(p)
    for j, ps in rows.items():
        # contiguous runs only
        ps.sort(); run = [ps[0]]
        for p in ps[1:] + [None]:
            if p is not None and abs(p[0] - run[-1][0]) < 1.8: run.append(p); continue
            x0, x1 = run[0][0], run[-1][0]; y = run[0][1]
            hall((x0 + x1) / 2, y, z, x1 - x0 + 1.05, 1.0, h, wall, roof)
            for t in range(len(run)):  # roof vents along the hall
                box(run[t][0], y + 0.25, z + h + 0.06, 0.3, 0.2, 0.12, 'w_steel_dk', bev=0.01)
            if p is not None: run = [p]

def shop(var, L, accent, kind):
    w, h = (3, 2) if kind == 'elec' else (3, 3)
    tiles, pos = rect_pos(w, h, var); base(tiles, L, 191 + len(kind)); z = 0.13
    if kind == 'elec':
        row_halls(pos, z, 0.85, 'w_white', 'w_gun')
        xs = [p[0] for p in pos.values()]; ys = [p[1] for p in pos.values()]
        for j in (0, 1):
            ps = [p for (i, jj), p in pos.items() if jj == j]
            box(sum(p[0] for p in ps) / len(ps), ps[0][1], z + 0.42, max(p[0] for p in ps) - min(p[0] for p in ps) + 1.08, 1.04, 0.08, 'greenlight', bev=0)
        for k in ((0, 0), (2, 0)): cyl(*pos[k], z + 0.85, 0.2, 0.3, 'w_steel', seg=16)
        antenna(*pos[(1, 1)], z + 0.91, 1.0)
        return tiles
    row_halls(pos, z, 0.75, 'w_steel', 'w_gun', skip=((1, 1),))
    x, y = pos[(1, 1)]
    cyl(x, y, z, 0.6, 0.2, 'w_gun', seg=24)
    if kind == 'fab':   # press tower
        box(x, y, z + 0.2, 0.6, 0.6, 1.4, accent, bev=0.03); box(x, y, z + 1.0, 0.75, 0.3, 0.12, 'w_steel_dk')
        hotspot('sparks', x, y - 0.4, z + 0.3)
    else:               # gear tower
        cyl(x, y, z + 0.2, 0.4, 1.2, accent, seg=24)
        o = cyl(0, 0, 0, 0.45, 0.12, 'w_steel_dk', seg=16); o.rotation_euler = (math.radians(90), 0, 0); o.location = (x, y - 0.4, z + 1.0)
    stack(pos[(2, 0)][0] + 0.25, pos[(2, 0)][1], z + 0.75, 0.08, 0.6)
    return tiles

def assembly_plant(var, L):
    tiles, pos = rect_pos(4, 3, var); base(tiles, L, 211); z = 0.13
    for j in (0, 2):
        xs = [pos[(i, j)][0] for i in range(4)]; y = sum(pos[(i, j)][1] for i in range(4)) / 4
        box((min(xs) + max(xs)) / 2, y, z, max(xs) - min(xs) + 0.9, 0.95, 1.0, 'w_steel', bev=0.03)
        o = hcyl((min(xs) + max(xs)) / 2, y, z + 1.0, 0.42, max(xs) - min(xs) + 0.7, 'w_corr', seg=24)
    xs = [pos[(i, 1)][0] for i in range(4)]; y = sum(pos[(i, 1)][1] for i in range(4)) / 4
    box((min(xs) + max(xs)) / 2, y, z, max(xs) - min(xs) + 0.9, 0.7, 0.05, 'concrete', bev=0)
    for d in (-0.15, 0.15): box((min(xs) + max(xs)) / 2, y + d, z + 0.05, max(xs) - min(xs) + 0.8, 0.03, 0.03, 'w_steel', bev=0)
    for gx in (min(xs) - 0.1, max(xs) + 0.1):
        for d in (-0.4, 0.4): box(gx, y + d, z, 0.08, 0.08, 1.3, 'w_orange', bev=0)
        box(gx, y, z + 1.3, 0.12, 0.9, 0.1, 'w_orange', bev=0)
    box((min(xs) + max(xs)) / 2, y + 0.4, z + 1.3, max(xs) - min(xs) + 0.3, 0.08, 0.08, 'w_orange', bev=0)
    box((min(xs) + max(xs)) / 2, y - 0.4, z + 1.3, max(xs) - min(xs) + 0.3, 0.08, 0.08, 'w_orange', bev=0)
    box((min(xs) + max(xs)) / 2 + 0.3, y, z + 0.1, 0.7, 0.4, 0.3, 'w_blue')  # vehicle on the line
    return tiles

# ---- vehicles (face +X)
def wheels(axles, s, half_w, r=0.13, m='rubber'):
    for ax in axles:
        for sy in (-half_w, half_w):
            hcyl(ax * s, sy * s, r * s, r * s, 0.1 * s, m, rot=math.radians(90), seg=20)
            hcyl(ax * s, sy * 1.16 * s, r * s, r * 0.55 * s, 0.02 * s, 'w_steel_dk', rot=math.radians(90), seg=12)

def unit_levels(L, s, cab_x, roof_z, stripe_len):
    def B(x, y, z, sx, sy, sz, m, bev=0.0): return box(x * s, y * s, z * s, sx * s, sy * s, sz * s, m, bev=bev * s)
    if L >= 2: B(cab_x, 0, roof_z, 0.08, 0.36, 0.03, 'lamp')
    if L >= 3:
        for sy in (0.27, -0.27): B(cab_x, sy, roof_z - 0.3, 0.28, 0.02, 0.16, 'w_steel')
    if L >= 5: cyl((cab_x - 0.1) * s, -0.14 * s, roof_z * s, 0.012 * s, 0.35 * s, 'w_steel_dk', seg=6, bev=0)
    if L >= 6:
        for sy in (0.27, -0.27): B(cab_x - 0.45, sy, roof_z - 0.25, 0.2, 0.04, 0.1, 'w_orange')
    if L >= 7:
        for sy in (0.26, -0.26): B(cab_x - 0.5, sy, roof_z - 0.35, stripe_len, 0.012, 0.05, f'tier{L}')
    if L >= 8: sphere((cab_x - 0.15) * s, 0.12 * s, (roof_z + 0.04) * s, 0.045 * s, 'lamp', half=False, seg=10)
    if L >= 9: geodome(cab_x * s, 0, (roof_z + 0.03) * s, 0.14 * s, seed=3, sub=1, panel_mix=(('glass_dk', 0.7), ('w_panel', 0.3)), frame_w=0.012)
    if L >= 10: B(cab_x, 0, roof_z - 0.38, 0.37, 0.505, 0.03, 'tier10')

def harvester(var, L):
    s = 1.35
    def B(x, y, z, sx, sy, sz, m, bev=0.02): return box(x * s, y * s, z * s, sx * s, sy * s, sz * s, m, bev=bev * s)
    for sy in (-0.24, 0.24):  # tracks
        B(0, sy, 0.02, 1.0, 0.16, 0.2, 'rubber', 0.05)
        for ax in (-0.35, 0, 0.35): hcyl(ax * s, sy * 1.06 * s, 0.11 * s, 0.07 * s, 0.02 * s, 'w_steel_dk', rot=math.radians(90), seg=12)
    B(0, 0, 0.2, 0.9, 0.4, 0.22, 'w_orange', 0.03)
    B(-0.15, 0, 0.42, 0.5, 0.4, 0.2, 'w_steel_dk')                      # ore bin
    B(0.25, 0.08, 0.42, 0.28, 0.25, 0.26, 'w_orange', 0.04)             # cab
    B(0.39, 0.08, 0.5, 0.02, 0.2, 0.12, 'glass_dk', 0)
    o = B(0, 0, 0, 0.7, 0.07, 0.07, 'yellow'); o.rotation_euler = (0, math.radians(-30), 0); o.location = (0.55 * s, -0.12 * s, 0.6 * s)  # boom
    o = B(0, 0, 0, 0.5, 0.06, 0.06, 'yellow'); o.rotation_euler = (0, math.radians(50), 0); o.location = (0.95 * s, -0.12 * s, 0.6 * s)
    B(1.05, -0.12, 0.1, 0.16, 0.22, 0.14, 'w_steel_dk')                 # bucket
    unit_levels(L, s, 0.25, 0.68, 0.6)

def grader(var, L):
    s = 1.35
    def B(x, y, z, sx, sy, sz, m, bev=0.02): return box(x * s, y * s, z * s, sx * s, sy * s, sz * s, m, bev=bev * s)
    wheels((-0.35, 0.35), s, 0.25, 0.16)
    B(0, 0, 0.16, 0.95, 0.36, 0.2, 'yellow', 0.03)
    B(-0.15, 0, 0.36, 0.32, 0.36, 0.3, 'w_steel_dk', 0.03)              # cab
    B(0.015, 0, 0.45, 0.02, 0.3, 0.14, 'glass_dk', 0)
    B(0.6, 0, 0.06, 0.08, 0.75, 0.22, 'w_steel', 0.01)                  # blade
    for sy in (-0.2, 0.2): B(0.48, sy, 0.15, 0.25, 0.04, 0.04, 'w_gun', 0)
    B(-0.45, 0, 0.36, 0.12, 0.2, 0.2, 'w_gun')
    unit_levels(L, s, -0.15, 0.66, 0.5)

LEVELLED = {'warehouse': (warehouse, 2), 'living_quarters': (living_quarters, 1), 'water_tanks': (water_tanks, 1),
            'ore_processor': (ore_processor, 2), 'greenhouse': (greenhouse, 2), 'food_storage': (food_storage, 2),
            'university': (university, 2), 'water_pump': (water_pump, 1), 'ice_boiler': (ice_boiler, 1),
            'water_intake': (water_intake, 1), 'ice_drill': (ice_drill, 1)}
SINGLE = {'solar_array': (solar_array, 2), 'battery_bank': (battery_bank, 1), 'combustion_plant': (combustion_plant, 2),
          'wind_turbine': (wind_turbine, 1), 'fission_reactor': (fission_reactor, 2), 'fusion_reactor': (fusion_reactor, 1),
          'space_launcher': (space_launcher, 2), 'material_converter': (material_converter, 2), 'parts_depot': (parts_depot, 2),
          'fabrication_shop': (lambda v, L: shop(v, L, 'w_orange', 'fab'), 2), 'mechanical_shop': (lambda v, L: shop(v, L, 'w_blue', 'mech'), 2),
          'electronics_shop': (lambda v, L: shop(v, L, 'w_white', 'elec'), 2), 'assembly_plant': (assembly_plant, 2)}
UNITS = {'transport': transport, 'harvester': harvester, 'grader': grader}
REGISTRY = {}
for nm, (fn, nv) in LEVELLED.items():
    for L in range(1, 11): REGISTRY[f'{nm}@{L}'] = (fn, nv, 12)
    REGISTRY[f'{nm}@band'] = (fn, nv, 12)
for nm, (fn, nv) in SINGLE.items(): REGISTRY[f'{nm}@1'] = (fn, nv, 12)
for nm, fn in UNITS.items():
    for L in range(1, 11): REGISTRY[f'{nm}@{L}'] = (fn, 1, 24)
