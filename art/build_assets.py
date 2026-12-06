"""Render every sprite of the asset library (run with the bpy Python).
usage: python build_assets.py -- OUTDIR [PPU] [only-id,...]
Writes OUTDIR/<id>/<variant>_<frame>.png and OUTDIR/<id>/meta.json (pivot per frame)."""
import sys, os, json, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *
import models, bpy
from bpy_extras.object_utils import world_to_camera_view

args = sys.argv[sys.argv.index('--') + 1:]
OUT = args[0]; PPU = float(args[1]) if len(args) > 1 else 32.0
ONLY = set(args[2].split(',')) if len(args) > 2 else None

# id: (builder, variants, frames). Buildings: variant = parity of the centre row (rectangles only),
# 12 frames of 30 degrees. Units: 24 headings of 15 degrees.
REG = models.REGISTRY
CANVAS = {}

def scene_bounds():
    xs, ys, zs = [], [], []
    for o in bpy.context.scene.objects:
        if o.type != 'MESH' or o.name.startswith('ground'): continue
        for c in o.bound_box:
            w = o.matrix_world @ Vector(c); xs.append(w.x); ys.append(w.y); zs.append(w.z)
    rho = max(math.hypot(x, y) for x, y in zip(xs, ys))
    return rho, max(zs)

for sid, (fn, variants, frames) in REG.items():
    if ONLY and sid not in ONLY: continue
    os.makedirs(f'{OUT}/{sid}', exist_ok=True)
    meta = {'ppu': PPU, 'frames': frames, 'variants': variants, 'pivots': {}}
    for var in range(variants):
        reset(); bpy.context.scene.cycles.samples = int(os.environ.get('SAMPLES', 32))
        lvl = sid.split('@')[1] if '@' in sid else '1'
        BAND['on'] = lvl == 'band'                     # the level-colour band layer: level 1 with the band
        fn(var, 1 if lvl == 'band' else int(lvl))
        bpy.context.view_layer.update()
        rho, H = scene_bounds()
        if '@' in sid:  # every level shares the canvas of the top level, so the levels line up pixel for pixel
            key = (sid.split('@')[0], var)
            if key not in CANVAS:
                BAND['on'] = False; reset(); fn(var, 10); bpy.context.view_layer.update(); CANVAS[key] = scene_bounds()
                BAND['on'] = lvl == 'band'
                reset(); bpy.context.scene.cycles.samples = int(os.environ.get('SAMPLES', 32))
                fn(var, 1 if lvl == 'band' else int(lvl)); bpy.context.view_layer.update()
            rho, H = CANVAS[key]
        g = shadow_catcher(rho + 3)
        el = math.radians(ELEV)
        wbu = 2 * (rho + 0.6) + 2.5             # room for the shadow on the right
        hbu = 2 * (rho + 0.6) * 0.58 + H * math.cos(el) + 1.6
        Wp, Hp = int(math.ceil(wbu * PPU / 4) * 4), int(math.ceil(hbu * PPU / 4) * 4)
        FR = [int(x) for x in os.environ['FRAMES'].split(',')] if os.environ.get('FRAMES') else range(frames)
        for f in FR:
            step = 360.0 / frames
            # target chosen so the model sits in the canvas: shift right for the shadow, up for height
            cam = camera(f * step, max(Wp, Hp) / PPU, target=(0, 0, 0))
            bpy.context.view_layer.update()
            # move the camera in its own plane so the content is centred
            right = cam.matrix_world.to_3x3() @ Vector((1, 0, 0)); up = cam.matrix_world.to_3x3() @ Vector((0, 1, 0))
            cam.location = cam.location + right * 1.25 + up * (H * math.cos(el) / 2 - 0.3)
            bpy.context.view_layer.update()
            path = f'{OUT}/{sid}/{var}_{f:02d}.png'
            render(path, Wp, Hp)
            p = world_to_camera_view(bpy.context.scene, cam, Vector((0, 0, 0)))
            meta['pivots'][f'{var}_{f:02d}'] = [p.x * Wp, (1 - p.y) * Hp]
            bpy.data.objects.remove(cam)
    json.dump(meta, open(f'{OUT}/{sid}/meta.json', 'w'), indent=1)
    print('done', sid, flush=True)
