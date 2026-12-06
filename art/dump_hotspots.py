"""Write the animated points of every model and level: python dump_hotspots.py -- OUT.txt (bpy)
Line: id@level variant kind x y z  (model units: hex radius = 1, Blender axes)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import *
import kit, models, bpy
out = sys.argv[sys.argv.index('--') + 1]
lines = []
for sid, (fn, variants, frames) in models.REGISTRY.items():
    if sid.endswith('@band') or frames != 12: continue
    for var in range(variants):
        reset(); fn(var, int(sid.split('@')[1]))
        for k, x, y, z in kit.HOT: lines.append(f'{sid} {var} {k} {x} {y} {z}')
open(out, 'w').write('# id@level variant kind x y z (model units, hex radius = 1)\n' + '\n'.join(lines) + '\n')
print(len(lines), 'hotspots')
