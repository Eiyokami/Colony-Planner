# Shared modelling kit for Colony Planner sprites (run inside bpy).
import bpy, bmesh, math
from mathutils import Vector, Matrix
S3 = math.sqrt(3)
ELEV = math.degrees(math.asin(0.58))  # matches the game's ISO squash

def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.device = 'CPU'
    sc.cycles.samples = 48
    sc.cycles.use_denoising = True
    sc.render.film_transparent = True
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGBA'
    sc.view_settings.view_transform = 'Standard'
    sc.view_settings.look = 'None'
    sc.cycles.max_bounces = 4
    w = bpy.data.worlds.new("W"); sc.world = w; w.use_nodes = True
    nt = w.node_tree; bg = nt.nodes['Background']
    sky = nt.nodes.new('ShaderNodeTexGradient')  # cheap sky: blue top, warm ground bounce
    mp = nt.nodes.new('ShaderNodeMapping'); tc = nt.nodes.new('ShaderNodeTexCoord')
    mp.inputs['Rotation'].default_value = (0, math.radians(-90), 0)
    ramp = nt.nodes.new('ShaderNodeValToRGB')
    ramp.color_ramp.elements[0].color = (0.75, 0.82, 0.95, 1)
    ramp.color_ramp.elements[1].color = (0.30, 0.28, 0.26, 1)
    nt.links.new(tc.outputs['Generated'], mp.inputs['Vector'])
    nt.links.new(mp.outputs['Vector'], sky.inputs['Vector'])
    nt.links.new(sky.outputs['Fac'], ramp.inputs['Fac'])
    nt.links.new(ramp.outputs['Color'], bg.inputs['Color'])
    bg.inputs['Strength'].default_value = 0.75
    sun = bpy.data.lights.new("Sun", 'SUN'); sun.energy = 4.0; sun.color = (1.0, 0.95, 0.88); sun.angle = math.radians(3)
    so = bpy.data.objects.new("Sun", sun); sc.collection.objects.link(so)
    so.rotation_euler = (math.radians(48), 0, math.radians(-135))  # from the upper left of the screen (view 0)
    MATS.clear(); HOT.clear()

MATS = {}
HOT = []   # animated points (kind, x, y, z) the game draws over the sprite: smoke, steam, lights, rotors
def hotspot(kind, x, y, z): HOT.append((kind, round(x, 3), round(y, 3), round(z, 3)))
def mat(name):
    if name in MATS: return MATS[name]
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes['Principled BSDF']
    def noise_rough(lo, hi, scale=8.0):
        n = nt.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = scale
        r = nt.nodes.new('ShaderNodeMapRange'); r.inputs['To Min'].default_value = lo; r.inputs['To Max'].default_value = hi
        nt.links.new(n.outputs['Fac'], r.inputs['Value']); nt.links.new(r.outputs['Result'], b.inputs['Roughness'])
    P = {
        'steel':    ((0.50, 0.52, 0.55), 1.0, 0.30),
        'corr':     ((0.50, 0.52, 0.55), 1.0, 0.28),
        'steel_dk': ((0.22, 0.23, 0.25), 0.9, 0.38),
        'gun':      ((0.06, 0.065, 0.075), 0.7, 0.42),
        'blue':     ((0.02, 0.09, 0.40), 0.25, 0.22),
        'blue_lt':  ((0.08, 0.28, 0.75), 0.3, 0.25),
        'orange':   ((0.85, 0.42, 0.06), 0.3, 0.40),
        'yellow':   ((0.95, 0.70, 0.05), 0.1, 0.50),
        'concrete': ((0.30, 0.30, 0.29), 0.0, 0.92),
        'asphalt':  ((0.10, 0.10, 0.11), 0.0, 0.85),
        'glass':    ((0.25, 0.45, 0.6), 0.0, 0.08),
        'white':    ((0.80, 0.81, 0.82), 0.2, 0.40),
        'rubber':   ((0.03, 0.03, 0.03), 0.0, 0.80),
    }
    if name == 'hazard':
        wv = nt.nodes.new('ShaderNodeTexWave'); wv.wave_profile = 'SAW'; wv.inputs['Scale'].default_value = 3.0
        wv.bands_direction = 'DIAGONAL'
        tc = nt.nodes.new('ShaderNodeTexCoord'); nt.links.new(tc.outputs['Object'], wv.inputs['Vector'])
        ramp = nt.nodes.new('ShaderNodeValToRGB'); ramp.color_ramp.interpolation = 'CONSTANT'
        ramp.color_ramp.elements[0].color = (0.95, 0.65, 0.02, 1); ramp.color_ramp.elements[1].position = 0.5
        ramp.color_ramp.elements[1].color = (0.02, 0.02, 0.02, 1)
        nt.links.new(wv.outputs['Fac'], ramp.inputs['Fac']); nt.links.new(ramp.outputs['Color'], b.inputs['Base Color'])
        b.inputs['Roughness'].default_value = 0.6
    elif name == 'lamp':
        b.inputs['Base Color'].default_value = (1.0, 0.85, 0.55, 1)
        b.inputs['Emission Color'].default_value = (1.0, 0.8, 0.45, 1); b.inputs['Emission Strength'].default_value = 3
    elif name == 'window':
        b.inputs['Base Color'].default_value = (0.15, 0.3, 0.45, 1); b.inputs['Roughness'].default_value = 0.1
        b.inputs['Emission Color'].default_value = (0.4, 0.75, 1.0, 1); b.inputs['Emission Strength'].default_value = 0.6
    else:
        c, met, rough = P[name]
        b.inputs['Base Color'].default_value = (*c, 1); b.inputs['Metallic'].default_value = met
        b.inputs['Roughness'].default_value = rough
        if name in ('steel', 'steel_dk', 'concrete', 'gun'): noise_rough(rough * 0.7, min(1, rough * 1.4), 12 if name != 'concrete' else 30)
        if name == 'concrete':  # stains and cracks
            n = nt.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = 5; n.inputs['Detail'].default_value = 8
            ramp = nt.nodes.new('ShaderNodeValToRGB')
            ramp.color_ramp.elements[0].color = (0.075, 0.072, 0.068, 1); ramp.color_ramp.elements[1].color = (0.22, 0.215, 0.205, 1)
            nt.links.new(n.outputs['Fac'], ramp.inputs['Fac'])
            vo = nt.nodes.new('ShaderNodeTexVoronoi'); vo.feature = 'DISTANCE_TO_EDGE'; vo.inputs['Scale'].default_value = 2.5
            nz = nt.nodes.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 3
            tcc = nt.nodes.new('ShaderNodeTexCoord'); mx = nt.nodes.new('ShaderNodeMix'); mx.data_type = 'VECTOR'
            mx.inputs['Factor'].default_value = 0.25
            nt.links.new(tcc.outputs['Object'], mx.inputs[4]); nt.links.new(nz.outputs['Color'], mx.inputs[5])
            nt.links.new(mx.outputs[1], vo.inputs['Vector'])
            cr = nt.nodes.new('ShaderNodeMapRange'); cr.inputs['From Min'].default_value = 0.0; cr.inputs['From Max'].default_value = 0.025
            cr.inputs['To Min'].default_value = 0.6; cr.inputs['To Max'].default_value = 1.0
            nt.links.new(vo.outputs['Distance'], cr.inputs['Value'])
            mul = nt.nodes.new('ShaderNodeMix'); mul.data_type = 'RGBA'; mul.blend_type = 'MULTIPLY'; mul.inputs['Factor'].default_value = 1
            nt.links.new(ramp.outputs['Color'], mul.inputs[6]); nt.links.new(cr.outputs['Result'], mul.inputs[7])
            nt.links.new(mul.outputs[2], b.inputs['Base Color'])
        if name == 'corr':  # corrugated sheet: bands along the object's Z
            tcc = nt.nodes.new('ShaderNodeTexCoord'); wv = nt.nodes.new('ShaderNodeTexWave')
            wv.wave_type = 'BANDS'; wv.bands_direction = 'Z'; wv.inputs['Scale'].default_value = 5
            bp = nt.nodes.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = 0.6; bp.inputs['Distance'].default_value = 0.02
            nt.links.new(tcc.outputs['Object'], wv.inputs['Vector']); nt.links.new(wv.outputs['Fac'], bp.inputs['Height'])
            nt.links.new(bp.outputs['Normal'], b.inputs['Normal'])
        if name in ('steel', 'corr', 'steel_dk', 'blue', 'blue_lt', 'gun', 'orange', 'white'):  # grime in crevices
            ao = nt.nodes.new('ShaderNodeAmbientOcclusion'); ao.inputs['Distance'].default_value = 0.35
            gn = nt.nodes.new('ShaderNodeTexNoise'); gn.inputs['Scale'].default_value = 14; gn.inputs['Detail'].default_value = 6
            mr = nt.nodes.new('ShaderNodeMath'); mr.operation = 'MULTIPLY_ADD'
            nt.links.new(gn.outputs['Fac'], mr.inputs[0]); mr.inputs[1].default_value = 0.35; mr.inputs[2].default_value = 0.65
            mm = nt.nodes.new('ShaderNodeMath'); mm.operation = 'MULTIPLY'
            nt.links.new(ao.outputs['AO'], mm.inputs[0]); nt.links.new(mr.outputs[0], mm.inputs[1])
            dirt = nt.nodes.new('ShaderNodeMix'); dirt.data_type = 'RGBA'
            inv = nt.nodes.new('ShaderNodeMath'); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0
            nt.links.new(mm.outputs[0], inv.inputs[1]); nt.links.new(inv.outputs[0], dirt.inputs['Factor'])
            dirt.inputs[6].default_value = (*c, 1); dirt.inputs[7].default_value = (0.05, 0.045, 0.04, 1)
            nt.links.new(dirt.outputs[2], b.inputs['Base Color'])
    MATS[name] = m
    return m

def link(o, m=None):
    bpy.context.scene.collection.objects.link(o)
    if m: o.data.materials.append(mat(m))
    return o

def mesh_obj(name, bm, m=None):
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); link(o, m)
    for p in me.polygons: p.use_smooth = False
    return o

def smooth(o, angle=40):
    for p in o.data.polygons: p.use_smooth = True
    try:
        mod = o.modifiers.new("ws", 'WEIGHTED_NORMAL')
    except Exception: pass
    o.data.set_sharp_from_angle(angle=math.radians(angle)) if hasattr(o.data, 'set_sharp_from_angle') else None
    return o

def bevel(o, w=0.03, seg=2):
    mod = o.modifiers.new("bv", 'BEVEL'); mod.width = w; mod.segments = seg; mod.limit_method = 'ANGLE'
    return o

# ---------- primitives ----------
def box(cx, cy, z0, sx, sy, sz, m, rot=0, bev=0.02):
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts)
    bmesh.ops.rotate(bm, cent=(0, 0, 0), matrix=Matrix.Rotation(rot, 3, 'Z'), verts=bm.verts)
    bmesh.ops.translate(bm, vec=(cx, cy, z0 + sz / 2), verts=bm.verts)
    o = mesh_obj("box", bm, m)
    if bev: bevel(o, bev)
    return o

def cyl(cx, cy, z0, r, h, m, seg=32, r2=None, cap=True, bev=0.015):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=cap, cap_tris=False, segments=seg, radius1=r, radius2=r if r2 is None else r2, depth=h)
    bmesh.ops.translate(bm, vec=(cx, cy, z0 + h / 2), verts=bm.verts)
    o = mesh_obj("cyl", bm, m); smooth(o)
    if bev: bevel(o, bev)
    return o

def hcyl(cx, cy, z, r, length, m, rot=0, seg=32):  # horizontal cylinder along local X
    o = cyl(0, 0, -length / 2, r, length, m, seg)
    o.rotation_euler = (0, math.radians(90), rot); o.location = (cx, cy, z)
    return o

def sphere(cx, cy, z, r, m, half=True, seg=32):
    bm = bmesh.new(); bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=seg // 2, radius=r)
    if half: bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.co.z < -1e-4], context='VERTS')
    bmesh.ops.translate(bm, vec=(cx, cy, z), verts=bm.verts)
    o = mesh_obj("sph", bm, m); smooth(o, 80)
    if m == 'lamp' and not half: hotspot('beacon' if r >= 0.07 else 'blink', cx, cy, z)
    return o

def torus(cx, cy, z, R_, r, m):
    bpy.ops.mesh.primitive_torus_add(major_radius=R_, minor_radius=r, location=(cx, cy, z), major_segments=48, minor_segments=12)
    o = bpy.context.active_object; o.data.materials.append(mat(m)); smooth(o, 80); return o

# ---------- hex geometry (Blender units: hex radius = 1, plan y flipped) ----------
def ax2xy(q, r): return (S3 * (q + r / 2.0), -1.5 * r)
def hex_corners(cx, cy, rad=1.0):
    return [(cx + rad * math.cos(math.radians(90 - 60 * i)), cy + rad * math.sin(math.radians(90 - 60 * i))) for i in range(6)]

def rect_footprint(w, h, parity=0):
    """Axial offsets from the centre tile, as Game::Footprint builds them (anchor row parity chosen so
    the centre row has the given parity)."""
    cy = 2 * 100 + parity; y = cy - h // 2; x = 50; cx = x + w // 2
    cq = cx - (cy - (cy & 1)) // 2; out = []
    for j in range(h):
        for i in range(w):
            px, py = x + i, y + j
            out.append((px - (py - (py & 1)) // 2 - cq, py - cy))
    return out

def pad(tiles, m='concrete', z=0.0, th=0.08, inset=0.0):
    """A slab covering the footprint hexes (union), slightly bevelled."""
    bm = bmesh.new(); vs = {}
    def V(p):
        k = (round(p[0], 4), round(p[1], 4))
        if k not in vs: vs[k] = bm.verts.new((p[0], p[1], z + th))
        return vs[k]
    for q, r in tiles:
        cx, cy = ax2xy(q, r); cs = hex_corners(cx, cy, 1.0 - inset)
        c = bm.verts.new((cx, cy, z + th)); vv = [V(p) for p in cs]
        for i in range(6): bm.faces.new((c, vv[(i + 1) % 6], vv[i])) if False else bm.faces.new((c, vv[i], vv[(i + 1) % 6]))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-3)
    bmesh.ops.dissolve_limit(bm, angle_limit=0.01, verts=bm.verts, edges=bm.edges)
    for f in bm.faces: f.normal_update()
    bm.faces.ensure_lookup_table()
    if len(bm.faces) and bm.faces[0].normal.z < 0: bmesh.ops.reverse_faces(bm, faces=bm.faces)
    ext = bmesh.ops.extrude_face_region(bm, geom=bm.faces[:])
    bmesh.ops.translate(bm, vec=(0, 0, -th - 0.05), verts=[e for e in ext['geom'] if isinstance(e, bmesh.types.BMVert)])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    o = mesh_obj("pad", bm, m); bevel(o, 0.03)
    return o

def hazard_ring(cx, cy, z, r, w=0.12):
    o = cyl(cx, cy, z, r, 0.02, 'hazard', seg=48, bev=0)
    i = cyl(cx, cy, z + 0.001, r - w, 0.025, 'concrete', seg=48, bev=0)
    return o

def shadow_catcher(size=30):
    bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=size)
    o = mesh_obj("ground", bm); o.is_shadow_catcher = True; return o

# ---------- camera / render ----------
def camera(view_deg, ortho, target=(0, 0, 0.6)):
    cam = bpy.data.cameras.new("Cam"); cam.type = 'ORTHO'; cam.ortho_scale = ortho
    co = bpy.data.objects.new("Cam", cam); link(co)
    el = math.radians(ELEV); az = math.radians(view_deg)
    d = 50
    # view 0: camera south of the scene (Blender -Y), looking north
    dirv = Vector((math.sin(az) * math.cos(el), -math.cos(az) * math.cos(el), math.sin(el)))
    co.location = Vector(target) + dirv * d
    co.rotation_euler = (math.radians(90) - el, 0, az)
    bpy.context.scene.camera = co
    sun = bpy.data.objects['Sun']; sun.rotation_euler = (math.radians(48), 0, math.radians(-135) + az)
    return co

def render(path, w, h):
    sc = bpy.context.scene; sc.render.resolution_x = w; sc.render.resolution_y = h; sc.render.resolution_percentage = 100
    sc.render.filepath = path; bpy.ops.render.render(write_still=True)

# ======================================================================= v2: wear, geodesics, levels
import random

def _grime(nt, b, base_rgb, rust=0.35, streak=True, edge=True):
    """Weathered paint/metal: dark grime in crevices, rust streaks running down, worn bright edges, dents."""
    N = nt.nodes; Lk = nt.links.new
    tc = N.new('ShaderNodeTexCoord')
    col = N.new('ShaderNodeRGB'); col.outputs[0].default_value = (*base_rgb, 1)
    cur = col.outputs[0]
    # panel-to-panel tint variation (large voronoi cells)
    vo = N.new('ShaderNodeTexVoronoi'); vo.inputs['Scale'].default_value = 2.2
    Lk(tc.outputs['Object'], vo.inputs['Vector'])
    vm = N.new('ShaderNodeMapRange'); vm.inputs['To Min'].default_value = 0.78; vm.inputs['To Max'].default_value = 1.12
    Lk(vo.outputs['Color'], vm.inputs['Value'])
    mul = N.new('ShaderNodeMix'); mul.data_type = 'RGBA'; mul.blend_type = 'MULTIPLY'; mul.inputs['Factor'].default_value = 1
    Lk(cur, mul.inputs[6]); Lk(vm.outputs['Result'], mul.inputs[7]); cur = mul.outputs[2]
    # rust streaks: noise stretched along Z
    if rust > 0:
        mp = N.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (9, 9, 0.8)
        Lk(tc.outputs['Object'], mp.inputs['Vector'])
        n = N.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = 3.0; n.inputs['Detail'].default_value = 6
        Lk(mp.outputs['Vector'], n.inputs['Vector'])
        r = N.new('ShaderNodeMapRange'); r.inputs['From Min'].default_value = 0.52; r.inputs['From Max'].default_value = 0.75
        r.inputs['To Max'].default_value = rust
        Lk(n.outputs['Fac'], r.inputs['Value'])
        mx = N.new('ShaderNodeMix'); mx.data_type = 'RGBA'
        Lk(r.outputs['Result'], mx.inputs['Factor']); Lk(cur, mx.inputs[6]); mx.inputs[7].default_value = (0.20, 0.08, 0.03, 1)
        cur = mx.outputs[2]
    # grime in crevices and near the ground
    ao = N.new('ShaderNodeAmbientOcclusion'); ao.inputs['Distance'].default_value = 0.4; ao.samples = 4
    gn = N.new('ShaderNodeTexNoise'); gn.inputs['Scale'].default_value = 16; gn.inputs['Detail'].default_value = 8
    gm = N.new('ShaderNodeMath'); gm.operation = 'MULTIPLY_ADD'; gm.inputs[1].default_value = 0.5; gm.inputs[2].default_value = 0.5
    Lk(gn.outputs['Fac'], gm.inputs[0])
    am = N.new('ShaderNodeMath'); am.operation = 'MULTIPLY'; Lk(ao.outputs['AO'], am.inputs[0]); Lk(gm.outputs[0], am.inputs[1])
    inv = N.new('ShaderNodeMath'); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0; Lk(am.outputs[0], inv.inputs[1])
    cl = N.new('ShaderNodeMath'); cl.operation = 'MULTIPLY'; cl.use_clamp = True; Lk(inv.outputs[0], cl.inputs[0]); cl.inputs[1].default_value = 1.3
    dm = N.new('ShaderNodeMix'); dm.data_type = 'RGBA'; Lk(cl.outputs[0], dm.inputs['Factor']); Lk(cur, dm.inputs[6])
    dm.inputs[7].default_value = (0.035, 0.03, 0.025, 1); cur = dm.outputs[2]
    # worn, scratched edges show bare metal
    if edge:
        ed = N.new('ShaderNodeAmbientOcclusion'); ed.inside = True; ed.only_local = True; ed.inputs['Distance'].default_value = 0.05; ed.samples = 4
        en = N.new('ShaderNodeTexNoise'); en.inputs['Scale'].default_value = 40
        em = N.new('ShaderNodeMath'); em.operation = 'MULTIPLY'; Lk(en.outputs['Fac'], em.inputs[0])
        ei = N.new('ShaderNodeMath'); ei.operation = 'SUBTRACT'; ei.inputs[0].default_value = 1.0; Lk(ed.outputs['AO'], ei.inputs[1])
        Lk(ei.outputs[0], em.inputs[1])
        er = N.new('ShaderNodeMapRange'); er.inputs['From Min'].default_value = 0.08; er.inputs['From Max'].default_value = 0.25
        Lk(em.outputs[0], er.inputs['Value'])
        mx = N.new('ShaderNodeMix'); mx.data_type = 'RGBA'; Lk(er.outputs['Result'], mx.inputs['Factor']); Lk(cur, mx.inputs[6])
        mx.inputs[7].default_value = (0.55, 0.55, 0.55, 1); cur = mx.outputs[2]
    Lk(cur, b.inputs['Base Color'])
    # dents and hammer marks
    bn = N.new('ShaderNodeTexNoise'); bn.inputs['Scale'].default_value = 7; bn.inputs['Detail'].default_value = 4
    bp = N.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = 0.25; bp.inputs['Distance'].default_value = 0.03
    Lk(bn.outputs['Fac'], bp.inputs['Height'])
    return bp

WORN = {  # name: (colour, metallic, roughness, rust)
    'w_steel':   ((0.42, 0.43, 0.45), 0.9, 0.42, 0.30),
    'w_steel_dk':((0.18, 0.19, 0.20), 0.85, 0.5, 0.35),
    'w_gun':     ((0.05, 0.055, 0.06), 0.6, 0.55, 0.25),
    'w_blue':    ((0.025, 0.09, 0.36), 0.25, 0.38, 0.30),
    'w_white':   ((0.62, 0.62, 0.60), 0.15, 0.5, 0.35),
    'w_orange':  ((0.75, 0.33, 0.04), 0.25, 0.5, 0.30),
    'w_corr':    ((0.42, 0.43, 0.45), 0.9, 0.38, 0.35),
    'w_panel':   ((0.46, 0.47, 0.47), 0.6, 0.5, 0.55),   # dome panels
    'w_rust':    ((0.22, 0.10, 0.05), 0.4, 0.75, 0.0),
}
TIER = {1: (1.0, 0.45, 0.05), 4: (0.10, 0.70, 1.0), 7: (0.62, 0.25, 1.0), 10: (1.0, 0.72, 0.15)}
def tier_rgb(L): return TIER[10] if L >= 10 else TIER[7] if L >= 7 else TIER[4] if L >= 4 else TIER[1]

_old_mat = mat
def mat(name):
    if name in MATS: return MATS[name]
    if name in WORN:
        c, met, rough, rust = WORN[name]
        m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; b = nt.nodes['Principled BSDF']
        b.inputs['Metallic'].default_value = met; b.inputs['Roughness'].default_value = rough
        bp = _grime(nt, b, c, rust)
        if name == 'w_corr':
            tc = nt.nodes.new('ShaderNodeTexCoord'); wv = nt.nodes.new('ShaderNodeTexWave')
            wv.wave_type = 'BANDS'; wv.bands_direction = 'Z'; wv.inputs['Scale'].default_value = 5
            add = nt.nodes.new('ShaderNodeMath'); add.operation = 'ADD'
            nt.links.new(tc.outputs['Object'], wv.inputs['Vector'])
            bn = bp.inputs['Height'].links[0].from_socket
            nt.links.new(wv.outputs['Fac'], add.inputs[0]); nt.links.new(bn, add.inputs[1]); nt.links.new(add.outputs[0], bp.inputs['Height'])
            bp.inputs['Strength'].default_value = 0.5
        nt.links.new(bp.outputs['Normal'], b.inputs['Normal'])
        MATS[name] = m; return m
    if name.startswith('tier'):
        L = int(name[4:]); c = tier_rgb(L)
        m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
        b.inputs['Base Color'].default_value = (*c, 1); b.inputs['Roughness'].default_value = 0.35
        b.inputs['Emission Color'].default_value = (*c, 1); b.inputs['Emission Strength'].default_value = 0.6 if L >= 7 else 0.15
        MATS[name] = m; return m
    if name == 'glass_dk':
        m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
        b.inputs['Base Color'].default_value = (0.05, 0.12, 0.16, 1); b.inputs['Roughness'].default_value = 0.08; b.inputs['Metallic'].default_value = 0.5
        b.inputs['Emission Color'].default_value = (0.3, 0.6, 0.9, 1); b.inputs['Emission Strength'].default_value = 0.15
        MATS[name] = m; return m
    if name in ('plant', 'solar', 'greenlight', 'hotvent', 'coal', 'redpaint', 'plasma', 'glass_gh', 'w_violet'):
        m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
        P = {'plant': ((0.08, 0.35, 0.06), 0, 0.7, None, 0), 'solar': ((0.015, 0.03, 0.12), 0.0, 0.6, None, 0),
             'greenlight': ((0.1, 0.6, 0.35), 0, 0.3, (0.2, 1.0, 0.6), 0.7), 'hotvent': ((1.0, 0.3, 0.05), 0, 0.4, (1.0, 0.35, 0.05), 4.0),
             'coal': ((0.25, 0.18, 0.1), 0, 0.95, None, 0), 'redpaint': ((0.55, 0.06, 0.04), 0.2, 0.4, None, 0),
             'plasma': ((0.8, 0.5, 1.0), 0, 0.2, (0.75, 0.45, 1.0), 5.0), 'glass_gh': ((0.4, 0.6, 0.55), 0, 0.05, None, 0),
             'w_violet': ((0.22, 0.18, 0.32), 0.4, 0.5, None, 0)}[name]
        b.inputs['Base Color'].default_value = (*P[0], 1); b.inputs['Metallic'].default_value = P[1]; b.inputs['Roughness'].default_value = P[2]
        if P[3]: b.inputs['Emission Color'].default_value = (*P[3], 1); b.inputs['Emission Strength'].default_value = P[4]
        if name == 'glass_gh': b.inputs['Alpha'].default_value = 0.45; b.inputs['Transmission Weight'].default_value = 0.0
        if name == 'solar':
            nt = m.node_tree; br = nt.nodes.new('ShaderNodeTexBrick'); tc = nt.nodes.new('ShaderNodeTexCoord')
            br.offset = 0.0; br.inputs['Scale'].default_value = 9; br.inputs['Mortar Size'].default_value = 0.03
            br.inputs['Brick Width'].default_value = 1.0; br.inputs['Row Height'].default_value = 1.0
            br.inputs['Color1'].default_value = (0.012, 0.025, 0.09, 1); br.inputs['Color2'].default_value = (0.02, 0.04, 0.13, 1)
            br.inputs['Mortar'].default_value = (0.35, 0.37, 0.4, 1)
            nt.links.new(tc.outputs['Object'], br.inputs['Vector']); nt.links.new(br.outputs['Color'], b.inputs['Base Color'])
            b.inputs['Specular IOR Level'].default_value = 0.25
        MATS[name] = m; return m
    if name == 'band':
        m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
        b.inputs['Base Color'].default_value = (0.9, 0.9, 0.9, 1); b.inputs['Roughness'].default_value = 0.4
        MATS[name] = m; return m
    if name == 'grime_concrete':
        m = _old_mat('concrete'); MATS[name] = m; return m
    return _old_mat(name)

def geodome(cx, cy, z, r, seed=0, sub=2, strut='w_blue', panel_mix=(('w_panel', 0.5), ('glass_dk', 0.22), ('w_rust', 0.1), ('w_steel_dk', 0.13), ('w_white', 0.05)),
            squash=1.0, frame_w=0.035):
    """Geodesic dome: flat-shaded icosphere half with panels of mixed weathered metal and dark glass, and a strut frame."""
    rnd = random.Random(seed)
    bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=r)
    bmesh.ops.rotate(bm, cent=(0, 0, 0), matrix=Matrix.Rotation(math.radians(rnd.random() * 72), 3, 'Z'), verts=bm.verts)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if sum(v.co.z for v in f.verts) / len(f.verts) < -0.02 * r], context='FACES')
    for v in bm.verts:
        if v.co.z < 0: v.co.z = 0
        v.co.z *= squash
    names = [p[0] for p in panel_mix]; weights = [p[1] for p in panel_mix]
    for f in bm.faces: f.material_index = rnd.choices(range(len(names)), weights)[0]
    bmesh.ops.translate(bm, vec=(cx, cy, z), verts=bm.verts)
    me = bpy.data.meshes.new('dome'); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new('dome', me); link(o)
    for n in names: me.materials.append(mat(n))
    for p in me.polygons: p.use_smooth = False
    # inset panels slightly so struts stand out
    fr = o.copy(); fr.data = me.copy(); link(fr)
    fr.data.materials.clear(); fr.data.materials.append(mat(strut))
    w = fr.modifiers.new('wf', 'WIREFRAME'); w.thickness = frame_w; w.use_even_offset = True; w.use_relative_offset = False
    w.offset = 1.0
    # footing ring
    cyl(cx, cy, z - 0.02, r * 1.03, 0.09, 'w_gun', seg=40)
    return o

def wear_decals(tiles, seed=0, z=0.13):
    """Oil stains and patched slabs on the pad."""
    rnd = random.Random(seed)
    for q, r in tiles:
        if rnd.random() < 0.35:
            x, y = ax2xy(q, r); x += rnd.uniform(-0.4, 0.4); y += rnd.uniform(-0.4, 0.4)
            o = cyl(x, y, z, rnd.uniform(0.15, 0.35), 0.004, 'asphalt', seg=16, bev=0); o.scale.y = rnd.uniform(0.5, 1)

def floodlight(x, y, z, h=1.4):
    cyl(x, y, z, 0.04, h, 'w_steel_dk', seg=8, bev=0)
    box(x, y, z + h, 0.18, 0.08, 0.06, 'w_gun', bev=0)
    box(x, y - 0.045, z + h - 0.01, 0.14, 0.01, 0.04, 'lamp', bev=0)
    hotspot('lamp', x, y - 0.05, z + h)

def antenna(x, y, z, h=0.9):
    cyl(x, y, z, 0.03, h, 'w_steel_dk', seg=6, bev=0)
    for k in range(3): cyl(x, y, z + h * (0.4 + 0.2 * k), 0.12 - 0.03 * k, 0.015, 'w_steel', seg=6, bev=0)
    sphere(x, y, z + h, 0.035, 'lamp', half=False, seg=8)

def dish(x, y, z, r=0.3, tilt=40, yaw=0):
    cyl(x, y, z, 0.05, 0.25, 'w_steel_dk', seg=8, bev=0)
    o = sphere(0, 0, 0, r, 'w_white', half=True, seg=20); o.scale.z = 0.35
    o.rotation_euler = (math.radians(180 - tilt), 0, math.radians(yaw)); o.location = (x, y, z + 0.3 + r * 0.3)
    cyl(x, y, z + 0.28, 0.015, r * 0.6, 'w_gun', seg=6, bev=0).rotation_euler = (math.radians(-tilt), 0, math.radians(yaw))

def ac_unit(x, y, z, a=0):
    box(x, y, z, 0.32, 0.24, 0.16, 'w_steel', rot=a, bev=0.015)
    cyl(x, y, z + 0.16, 0.08, 0.02, 'w_gun', seg=12, bev=0)

def solar_rack(x, y, z, a=0, n=2):
    for k in range(n):
        o = box(0, 0, 0, 0.42, 0.28, 0.02, 'glass_dk', bev=0)
        o.rotation_euler = (math.radians(25), 0, a)
        o.location = (x + math.cos(a + math.pi / 2) * (k - (n - 1) / 2) * 0.3, y + math.sin(a + math.pi / 2) * (k - (n - 1) / 2) * 0.3, z + 0.12)
        cyl(o.location.x, o.location.y, z, 0.015, 0.12, 'w_gun', seg=6, bev=0)

BAND = {'on': False}
def tier_band(tiles, L, z=0.13):
    """A strip along the outer edge of the pad. Rendered only in the band pass (in white): the game
    draws that layer tinted with the level's colour (orange, cyan, purple, gold)."""
    if not BAND['on']: return
    edges = {}
    for q, r in tiles:
        cx, cy = ax2xy(q, r); cs = hex_corners(cx, cy, 1.0)
        for i in range(6):
            a, b = cs[i], cs[(i + 1) % 6]
            k = tuple(sorted([(round(a[0], 2), round(a[1], 2)), (round(b[0], 2), round(b[1], 2))]))
            if k not in edges: edges[k] = [0, cx, cy]
            edges[k][0] += 1
    w = 0.05 + 0.006 * L
    for (a, b), (n, cx, cy) in edges.items():
        if n != 1: continue  # inner edge
        mx, my = (a[0] + b[0]) / 2, (a[1] + b[1]) / 2; L_ = math.hypot(b[0] - a[0], b[1] - a[1])
        mx, my = mx + (cx - mx) * 0.05, my + (cy - my) * 0.05
        box(mx, my, z - 0.06, L_ * 0.97, 0.1, 0.075, 'band', rot=math.atan2(b[1] - a[1], b[0] - a[0]), bev=0)
