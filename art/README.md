# Sprite library sources

The buildings and vehicles in `assets/sprites/` are pre-rendered from the 3D models in
this folder. Nothing here is needed to build or play the game; it is only needed to
change the art.

* `kit.py` – materials (weathered steel, blue paint, hazard stripes, concrete), geodesic
  domes, hex pads, the level colour band, and the camera and light that match the game's view.
* `models.py` – one function per building and vehicle. Every function takes
  `(variant, level)`; levels 2-10 only add parts, never remove them.
* `build_assets.py` – renders every sprite with Blender (Cycles, CPU):
  buildings from 12 view angles (30° steps), vehicles in 24 headings (15° steps),
  rectangular buildings twice (the centre row's parity changes their footprint).
* `pack.py` – crops the renders, stores levels 2-10 as layers over level 1, and packs
  them into square DXT5 pages with a full mip chain plus the index `sprites.cpa`.
* `dump_hotspots.py` – lists the animated points of every model (smoke and steam outlets,
  blinking lights, floodlights, the wind rotor, plasma, sparks) into `hotspots.txt`;
  the game draws those effects over the still sprites.
* `ladder.py` – a preview sheet of one model's 10 levels.

## Rebuilding

```
python3 -m venv bvenv && bvenv/bin/pip install bpy numpy pillow
bvenv/bin/python art/build_assets.py -- render 32            # every sprite (a few hours on 4 cores)
bvenv/bin/python art/build_assets.py -- render 32 warehouse@3  # or only some
python3 art/pack.py render assets/sprites
bvenv/bin/python art/dump_hotspots.py -- assets/sprites/hotspots.txt   # no rendering, about a minute
```

To add new models without re-rendering everything, render only them into a fresh folder, pack
that folder on its own, then append it to the library (new pages go after the existing ones):

```
bvenv/bin/python art/build_assets.py -- render_new 32 water_intake@1,water_intake@band,...
python3 art/pack.py render_new packed_new
python3 art/merge.py assets/sprites packed_new assets/sprites
```

`SAMPLES=16` (environment) trades quality for speed; `FRAMES=1` renders one angle only.

## Format (`assets/sprites/`)

`sprites.cpa` (little-endian): `"CPSA"`, version 1, float pixels per hex radius, page
count, sprite count; per page: width, height, file name; per sprite: id (`name@level`),
variant, frame, frame count, page, x, y, w, h, pivot x, pivot y (the ground point the
sprite stands on). Pages are DDS files (DXT5, square, mip levels down to 1×1) and are
loaded the first time one of their sprites is drawn.

`hotspots.txt`: one line per animated point, `id@level variant kind x y z`, in model units
(hex radius = 1, Blender axes: x east, y north, z up, before the building's rotation).
Every level lists all of its points.
