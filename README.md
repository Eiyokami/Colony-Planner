# Colony Planner: prototype

C++17 + [raylib](https://www.raylib.com) 5.5 on OpenGL 2.1. Buildings and vehicles are
pre-rendered sprites (see [Pre-rendered graphics](#pre-rendered-graphics)); the terrain and
everything else are plain triangles, so it runs on old laptops and integrated graphics.

![screenshot](screenshot.png)

## What it does

* **Generate** an asteroid, moon or planet. Pick the size, water (Random/Yes/No) and seed,
  then press **Generate map**. The same seed and settings always give the same map.
  **Name**: type a name for the map (it is also its file name); leave it empty for the
  automatic name (body, size and seed, shown greyed in the box). A name already used gets
  " (2)", " (3)"... so no map is overwritten.
* Every attribute of every tile (material, units left, element per-mille) is written to
  `maps/<name>.cpmap`. That file is the **distributable map**: copy it to another
  computer's `maps/` folder and it opens there. Only the terrain editor (below) changes it;
  a game never does.
* **Start playing** copies the map file to `saves/<name>_<date-time>.cpsave`, and all
  changes go into the copy. Saving happens with F5 and when you go back to the menu
  or close the window.
* **Inspect**: click a tile to see its material, units left and element distribution
  (percent and units). The column strip shows every layer of that column; click a
  cell to inspect it.
* **Layers**: switch between the surface view and a slice through any layer.
* **Overlay**: colour the map by how rich each tile is in one element or in water.
* **Heights** (H or the top-bar button): colour every tile by its height, one colour per
  height with alternating light and dark bands, plus contour lines where the height changes
  (thicker for a drop of 2 or more). A legend shows the colour of each height.
* Cliff faces always show one stripe per layer (alternating light/dark with a thin line),
  so you can count how high a cliff is. The tile under the mouse shows its height (and the
  water depth on a lake) next to the cursor.

## Shaping the terrain before playing

![terrain editor](screenshot-terrain.png)

When you open a map (not a saved game), the left side panel has the terrain tools:

* **Raise / Lower**: +1 / -1 height on every tile under the brush. Hold the button to repeat
  (4 times a second). New ground copies the composition of the old surface tile.
* **Flatten**: drag to set every tile to the height of the tile where you started. This is
  the quickest way to make room for a 3×3 processor or a 5×3 warehouse.
* **Smooth**: moves each tile toward the average of its neighbours.
* **Brush size**: 1, 3, 5, 7 or 9 tiles across (the - / + buttons, or comma / period).
* Heights stay inside the body's range (asteroid 4-8, moon 10-24, planet 18-42), and the
  bottom layer is never removed. Where the ground drops below the water level the sea
  fills it (frozen where the sea is frozen); raising ground out of the sea removes the water.
* **Undo** (Ctrl+Z) takes back the last brush strokes, up to 30.
* **Save map** writes the edits into `maps/<name>.cpmap`. Edits are also saved when you
  press **Start playing** (so the game starts on the edited map) and when you go back to
  the menu.

## People

![living quarters](screenshot-people.png)

**Starting a game.** **Start playing** asks for a difficulty, copies the map to `saves/`, and
then you place the **starting kit**, the bare minimum to get going. All of it is free and
ready at once (no construction):

1. **Living quarters** (7 flat tiles): the people, with food and water for the first minutes;
2. **Ore processor** (3×3);
3. **Warehouse** (5×3);
4. **Harvester** (any free dry tile);
5. **Transport** (any free dry tile; a road tile is laid under it for free);
6. on **Hard** only, a **second transport**: Hard has fewer people, and one transport alone
   can't haul materials, organics and food fast enough for the colony to grow.

The left panel lists the kit (green = placed), shows the card of the next item and has
**Undo last placement** (it takes back the last item, and the free road under a transport).
R turns a building. When everything is placed, press **Land the colony**: time starts, and
everything else (power aside from the lander's, water, food, machine parts, more vehicles) has
to be built. Vehicles no longer appear from nothing: after the landing they come from an
**assembly plant** (see **Production chain**).

| Difficulty | People | Food and water in the first quarters | Lander supplies |
|---|---|---|---|
| Easy | 40 | 12 minutes (first death after about 10 min with no supply, since people are born meanwhile) | +30% |
| Medium | 35 | 6 minutes | normal |
| Hard | 30 | 5 minutes (the first greenhouse food takes about 4 minutes to arrive) | normal |

**Living quarters (V, People tab)**: 7 tiles, homes for 50 people, holds 4,000 food and 1,500
water. It needs a **pipeline to water tanks** (water flows in at up to 2 units/s) and a **road**:
transports bring food from food storage, or straight from a greenhouse if storage is empty.

* Each person uses **6 food and 1.2 water per minute** (50 people: 300 food/min = one greenhouse,
  60 water/min = one pump).
* **Births:** one new person every **30 s** while some quarters has space, has workers, and holds
  at least **3 minutes** of food and water for one more person. Otherwise growth stops.
* **Deaths:** in a quarters that has run out of food or water, one person dies every **20 s**
  until supplies arrive. People whose quarters is bulldozed move to another one with space;
  homeless people also die one every 20 s.

**Workers.** Everything needs people to run:

| | People |
|---|---|
| Harvester | 6 |
| Transport | 4 |
| Ore processor | 5 |
| Greenhouse | 4 |
| Assembly plant | 6 |
| Electronics shop | 5 |
| Fabrication shop, mechanical shop | 4 each |
| University | 8 |
| Living quarters, warehouse, parts depot, water pump, food storage | 2 each |
| Water tanks | 1 |

Workers are handed out in this order: living quarters, pumps, tanks, greenhouses, food storage,
transports, harvesters, processors, warehouses, parts depots, assembly plants, machine shops,
universities. Whatever gets no workers stops (its label and
panel say "no workers"; a unit shows "No crew" and stands still) until the colony grows. Roads
and pipelines need nobody. The colony panel and the top right of the map show people, homes and
filled jobs. A full basic chain (quarters, pump, tanks, harvester, processor, warehouse, two
transports, greenhouse, food storage) needs 32 people; a parts depot, one machine shop and an
assembly plant add 12 more, so the colony has to grow a little before vehicles roll out.

### Building switches

Every building's panel has switches under its workers and power lines (its label on the map
shows when one is off):

* **Production** (machine shops): off, the shop makes no new parts. Its workers stay, idle, and
  it still draws power; a part already started waits and goes on when production is back on.
  Finished parts can still be collected or used.
* **Power** (every building that draws power, and power plants): off, the building is cut from
  the grid. It draws nothing and stops entirely, like a building without power. A power plant
  switched off gives nothing (and burns no fuel).
* **Staffing** (every building with workers): off, the building gets no workers. Workers
  already there finish the task in hand (a part, a vehicle, an ore unit, a conversion batch),
  then leave; the building stops. The freed people count as jobless, so they can work
  elsewhere or form construction crews, and the building no longer counts in the jobs needed.

The switches are kept in saves.

Transports have a fifth job, **Quarters** (food to living quarters). On Auto, a quarters with
less than 3 minutes of food left comes first.

Saves made before the starting kit keep their buildings and vehicles. A save that had not
landed yet starts the kit from the beginning.

## Research and upgrades

![research window](screenshot-research.png)

![university](screenshot-university.png)

**University (U, People tab)**: 3×3 flat tiles, employs **8 researchers** and makes **1 research
point per second**. The researchers live in the living quarters, so the university must be
**connected to a living quarters by road** (or touch it). Cost: 6,000 base metals, 3,500
advanced metals, 600 rare earths, 1,500 basic organics. It gets its workers after everything
else (research is the first thing to stop when people are short). Points from all working
universities go to one technology at a time.

**Technology tree: K** (or the Research button in the top bar). Every building with levels and
every vehicle can go from level 1 to **level 10**. Each level is one technology with its own
name (Ore refining goes from *Blast furnaces* through *Froth flotation* and *Isotope separation*
to *Atomic sorting*), so the tree has 17 fields of 9 technologies (levels 2 to 10), 153 in all:

| Group | Fields (building or vehicle) |
|---|---|
| Mining and storage | Ore refining (ore processor), Storage systems (warehouse), Inventory control (parts depot) |
| Industry | Metalworking (fabrication shop), Precision machining (mechanical shop), Electronics (electronics shop), Vehicle assembly (assembly plant) |
| Water | Pumping (water pump and water intake), Tank engineering (water tanks), Ice melting (ice boiler and ice drill) |
| Food and people | Hydroponics (greenhouse), Food preservation (food storage), Habitat design (living quarters), Research methods (university) |
| Vehicles | Excavation (harvester), Logistics (transport), Earthworks (grader) |

Each level needs the one before (a straight arrow) and, **from level 3, a technology from a
related field** (a curved link). Every field has three partners that it needs in turn, for
example Ore refining needs Excavation, then Pumping, then Metalworking, then Excavation again:
one level lower at levels 3, 6 and 9, two levels lower at the others. **Levels 5, 8 and 10 also
need Research methods** (two levels lower), and the production fields (parts depot, machine
shops, assembly plant) need a related field already at level 2. So reaching level 10 in one
field takes progress in most of the others. Links are green when what
they lead from is researched, brown when not; hovering a technology highlights its links. Each
technology card shows the building or vehicle, its level, its name and field, and its points
or progress; a gold ring holds the picture of a new building it unlocks. The window fills the
screen and scrolls both ways (mouse wheel, Shift+wheel, or drag; while it is open the wheel never zooms the map); the row headers on the left
(picture, how many are built, **Upgrade all**) and the level band on top stay in place. Click a
technology to research it; switching keeps the points already spent. Hover it to see its
effect, points, materials, what it needs and what a new one or an upgrade will cost at that level.

The parts depot gets more room with each level (2,000 parts × the level factor), machine shops make
parts faster, and assembly plants build vehicles faster. Their upgrades need machine parts like
the other buildings.

**Research uses materials, drawn as it goes.** Each technology has a material cost (4 units
per research point, in the same mix as what is being researched but **without base metals**:
an Ore refining level uses the advanced metals, rare earths and nitrates of an ore processor
at that level). The materials are taken from the colony stock
little by little, in step with the points: at 50% of the points, 50% of the materials are
used. When the stock runs short of one of them, research **pauses** ("Waiting for Rare
earths" in the university panel, the colony panel and on the node) and starts again on its
own once that material is back. The university panel shows the total and the use per minute.

| Building / unit | Technology | Points, level 2 → level 10 | Also needs at levels 3 / 6 / 9 |
|---|---|---|---|
| Ore processor | Ore refining | 230 → 830 | Pumping |
| Warehouse | Storage systems | 190 → 690 | Logistics |
| Water pump | Pumping | 190 → 690 | Ore refining |
| Water tanks | Tank engineering | 150 → 550 | Ore refining |
| Greenhouse | Hydroponics | 230 → 830 | Research methods |
| Food storage | Food preservation | 150 → 550 | Tank engineering |
| Living quarters | Habitat design | 230 → 830 | Hydroponics |
| University | Research methods | 300 → 1,100 | Habitat design |
| Ice boiler | Ice melting | 150 → 550 | Pumping |
| Harvester | Excavation | 230 → 830 | Ore refining |
| Transport | Logistics | 190 → 690 | Research methods |
| Grader | Earthworks | 190 → 690 | Excavation |

Each level adds 12% of the level 1 value: level 10 is ×2.08, a little above the old level 3
(×2). That applies to storage (processor, warehouse, tanks, food storage, quarters' food and
water), pump rate, processing speed, research points, harvester digging and ore carried,
transport cargo, grader speed and fill. Living quarters house 50 → 104 people, a greenhouse
grows 150 → 258 food per cycle from the same inputs, and units drive 6% faster per level
(level 10: 1.54× as fast). The whole tree is 50,550 points.

Once a level is researched:

* **New buildings and units** can be built straight at any researched level: pick it with the
  "Build at level" buttons in the build menu (two rows, 1-10) or comma / period. The cards
  show the cost at that level.
* **Existing ones stay at their level** until you upgrade them one level at a time, from their
  panel (or "Upgrade all" in the research window). An upgrade is done by a construction crew (see **Construction**) and takes 40% of the new
  level's build time; the building keeps working at its old level until then. Unit upgrades
  are instant.

A higher level costs more in total, with a different mix: for the same base metals it needs
more advanced metals and rare earths, more organics, and from level 4 also **nitrates**.
The mix moves in a straight line from level 1 to level 10:

| From the level 1 cost | Base metals | Advanced metals | Rare earths | Organics | Nitrates |
|---|---|---|---|---|---|
| Level 2 | ×1.03 | ×1.2 | ×1.39 (at least 1.2% of the base metals) | ×1.08 | - |
| Level 5 | ×1.11 | ×1.8 | ×2.56 (at least 4.9% of the base metals) | ×1.31 | 2.7% of the base metals |
| Level 10 | ×1.25 | ×2.8 | ×4.5 (at least 11% of the base metals) | ×1.7 | 6% of the base metals |

In total a new building costs about 1.1 times level 1 at level 2, 1.3-1.4 times at level 5 and
1.7-1.85 times at level 10. **Upgrading** one level keeps the frame, so it takes **little base metal and a lot of
advanced metal**: 8% of the new level's base metals, and for the rest the difference between
the two levels plus 10% of the new level's price for the work, plus advanced metals worth 20%
of the new level's base metals (for example an ore processor: 11,000 at level 1, 12,090 new
at level 2, or 580 base metals, 2,560 advanced metals and 260 rare earths to upgrade one). Bulldozing gives back 50% of the cost
at its current level.
Upgrades (and new buildings or vehicles above level 1) also need **machine parts**: see
**Production chain**. Research itself needs no parts.

**Older saves**: their levels are converted, level 2 becomes level 5 and level 3 becomes
level 9. Researched technologies are kept the same way (an old level 2 technology gives
levels 2 to 5, an old level 3 one levels 2 to 9). The technology that was in progress is dropped.

**Upgrades show.** A building or vehicle looks more advanced at each level, and every level
adds one detail of its own:

| Level | Colours | Buildings | Vehicles |
|---|---|---|---|
| 1 | raw, weathered | nothing extra | nothing extra |
| 2 | a little cleaner | amber band around the base, a mast with one lamp per level | an antenna with a lamp |
| 3 | cleaner | blinking lamps on the band, a floodlight arm on the mast | a sweeping light bar on the roof |
| 4 | clean steel | cyan band, a junction box with status lights | headlights and a faint glow underneath |
| 5 | clean steel | a dish on the mast | a side stripe in the band colour |
| 6 | clean steel | a solar panel beside the mast | a turning radar bar |
| 7 | white composite | violet band, a glowing foundation outline, a halo on the mast; the dish turns from level 8 | a bright glow underneath (it seems to hover) |
| 8 | white composite | a drone circling the building | rear thrusters |
| 9 | white composite | a second drone and a shield around the mast | a shield around the vehicle |
| 10 | gold sheen | gold band, a light beam and a turning gold ring | a gold ring |

Buildings also stand taller with each level (+4.5% per level, 40% at level 10) and vehicles a
little bigger. The technology tree shows each field's building or vehicle **as it looks at
that level**, and each row header shows it at the best level researched.

![foundries, transports and harvesters at levels 1 to 10](screenshot-levels.png)

![a level 10 foundry up close](screenshot-level10.png)

## Information panel (right)

The top shows the map's name, body, size and save file. While playing, the rest is split into
tabs (scroll a long tab with the mouse wheel over the panel):

* **Selected**: the building, unit, building site or tile you clicked (it opens by itself
  when you select something).
* **Colony**: population against homes, jobs, births and deaths, growth; food and water in
  store, eaten and drunk per minute, the actual change per minute and when it runs out;
  construction crews and sites; how many of each building and unit there are.
* **Alerts**: everything that needs you now, worst first: food or water running out (with the
  time left at the current rate) or already gone, living quarters with no food or water, power
  outages, homeless people, missing workers, greenhouses short of organics, nitrates or water,
  full processors and warehouses, pumps and boilers with no pipeline, plants, launchers and
  converters that are stopped, idle research and waiting vehicles. Each one is tagged URGENT,
  WARNING or NOTE; click it to select the building or vehicle and move the view there. The tab
  shows how many alerts there are, coloured by the worst one.
* **Stock**: each material with its change per minute and a small chart of the last minutes;
  warehouses, water tanks and food storage against their capacity; lander supplies left.
* **Power**: power used against needed, what could be supplied, batteries, day or night (with
  the time to dusk or dawn), wind; output of each kind of plant and use by each kind of building
  (and how many are without power).
* **Goals**: victory points and where they come from, people needed for the next 10 points,
  exports per material; research progress, the current technology and when it is done.
* **Log**: every event with its time (deaths, destroyed buildings, victory points...).

A red dot on a tab means something needs attention there (homeless people or missing workers,
not enough power); a yellow one on Goals means you have won. The charts cover the last 30
minutes of play (a point every 5 s of game time) and start again when a game is loaded. Hover
a chart to read its values.

![alerts tab](screenshot-alerts.png)

![information panel](screenshot-panel.png)

## Textures

Terrain, buildings and units are textured. The textures are generated in code when the game
starts (there are still no image files), in one texture atlas:

* **Ground** has its own look on each kind of body: dry, cracked soil with pebbles on planets,
  dusty regolith with small craters on moons, and broken rock on asteroids. Ice has thin cracks,
  water has ripples that drift, and bedrock shows dark strata. Cliff walls are textured layer
  by layer.
* **Ore composition** shows on the surface. The two richest elements of each tile (compared
  with the rest of the map) are drawn as specks, stronger where they are richer: silver grains
  (base metals), cyan veins (advanced metals), violet crystals (rare earths), olive tufts (basic
  organics), green lichen (complex organics), pale yellow salt crusts (nitrates), silver-grey
flakes (silicon), gold nuggets (precious metals) and green pits (radioactives). Heights
  colours and overlays stay plain.
* **Buildings** have metal panels with seams and rivets, concrete, or corrugated sheet depending
  on the kind, tread-plate pads, and real cells on the solar arrays. **Units** have hull panels
  and tracks, and a soft shadow.
* **Domes are geodesic**: triangular panels in staggered rings (warehouses, living quarters,
  tanks, the reactor and the observatory). The university gardens sit under glass domes.
* **The air outside can't be breathed.** Airlocks have yellow and black warning frames and a
  blinking status light, connecting tubes have pressure seals, and
  air scrubbers turn on the roofs. Tanks and the reactor carry hazard bands. On planets the sky
  is a murky yellow-green and toxic haze drifts slowly over the map.
* **Transport rover**: four big wheels per side that turn while it drives, a sealed white crew
  cabin with an airlock door, ladder, roof solar panels, a beacon and headlights (with beams at
  night), and a cargo deck behind it whose crates show what it carries (and how full it is). A
  small crane swings while it loads or unloads. Zoomed far out the simple version is drawn.
* **Harvester and grader** are rovers too, with the same sealed cabin and big wheels but their
  own shape: the harvester has three wheels per side, a yellow digging arm (dust flies while it
  digs) and an ore hopper that heaps up; the grader has two huge wheels per side, a striped
  blade in front and a bin at the back that fills with the ground it carries.
* **Buildings look lived in**: windows that light up warm at night when the building is
  staffed, air units with turning fans on the roofs, satellite dishes, floodlight masts, stacks
  of supply crates, ladders and catwalks on tanks, pipes between reactor parts, grow lights in
  the greenhouses, and small workers in pressure suits pacing outside working buildings.
* **Airlocks only where a road arrives**: a building gets an airlock on the edge of each tile
  that touches a road, so doors show where vehicles and people come and go.
* The sky behind the map is a haze on planets and a field of stars on moons and asteroids.

Press **F4** to turn the textures off (faster on very old machines).

### Pre-rendered graphics

![pre-rendered buildings at level 10](screenshot-sprites.png)

Buildings and vehicles are drawn from a library of sprites rendered offline from 3D models
(`assets/sprites/`, sources and build scripts in `art/`): weathered steel, deep blue panels,
hazard stripes and geodesic domes on dark concrete pads, lit from the upper left like the rest
of the map.

* **Every level looks different.** Each of the 9 buildings with levels and the 3 vehicles has
  10 versions: every level adds something (air units, an antenna, floodlights, a dish, solar
  racks, extra domes or tanks, a glass cupola, a gold beacon at level 10), and the edge of the
  pad takes the level's colour (orange 2-3, cyan 4-6, purple 7-9, gold 10).
* **Animated.** Working buildings smoke and steam, fusion and converter plasma pulses, the
  fabrication shop throws sparks, the wind turbine's blades turn with the wind, antenna lights
  blink, level 10 beacons glow gold, and floodlights come on at night.
* **Vehicles show what they do.** A harvester heaps ore in its bin, throws dust and rock chips
  while it digs and pours its ore out at the processor; a grader pushes a berm of earth ahead of
  its blade and carries fill in its back bin. Both raise dust when they drive off the road, in
  the colour of the ground.
* **The view turns in 30° steps** (Q / E or the < > buttons): the sprites are rendered from 12
  angles, and vehicles in 24 directions.
* **Light on old hardware.** The sprites are packed into DXT5-compressed texture pages with
  mipmaps (supported by every PC graphics chip since about 2001), and a page is loaded only the
  first time something on it is drawn.
* **F6** switches back to the classic triangle drawing. The game also uses the classic drawing
  for anything the library does not have, or if the graphics chip cannot load the pages.

![textures on a planet](screenshot-textures-planet.png)

![textures on a moon](screenshot-textures-moon.png)

![textured buildings](screenshot-textures-colony.png)

## Playing a saved game: buildings, roads and units

![build menu](screenshot-build.png)

![greenhouse and food storage](screenshot-farm.png)

Use the build menu on the left (surface view only). **Select** and **Bulldoze** are always
there; the rest is in twelve tabs: **Infra** (road, pipeline), **Mining** (ore processor),
**Storage** (warehouse, parts depot), **Water** (water pump, water tanks, ice boiler),
**Pockets** (water intake, ice drill),
**Farming** (greenhouse, food storage), **People** (living quarters, university), **Energy**
(solar array, wind turbine, battery bank), **Plants** (combustion plant, fission reactor,
fusion reactor), **Shops** (fabrication, mechanical and electronics shops), **Vehicles**
(assembly plant, and the cards to order a harvester, transport or grader) and **Export**
(space launcher, material converter). A card that still needs research is marked "Locked"
with the technology it needs.
Each card has a picture, its key and its cost (red when the stock is short), plus a
"+ N machine parts" line when it needs parts; hover it for a description. Everything costs
materials (and some things machine parts), paid when you place it, and is then **built over
time** (see **Construction** below). While placing a building, press **R** (or the Rotate button in the menu) to turn
its footprint by 60°; Shift+R turns it back. The green/red outline shows where it will go.
Materials are taken from the **colony stock**: lander supplies first, then warehouses, then
straight from the output waiting in ore processors (foundries). Machine parts are taken from the
lander's parts first, then parts depots, then straight from the finished parts waiting in
machine shops. So construction, upgrades, machine shops, assembly plants and research can use
what the foundries and shops make before a transport moves it; transports still haul what is
left to storage. The colony stock counts that waiting output (the Stock tab says how much is
still in foundries and shops), and each foundry's and shop's panel shows its own.
Bulldozing or removing something gives back 50% of its cost.
Buildings can stand on ground **or ice** (all tiles at the same height); only water is
refused.
Every building and unit has a **level** (1 to 10), shown at the top of its panel with the upgrade
button: see **Research and upgrades**. Terrain heights are called "height" in the UI.

| Item | Cost (material units; parts are machine parts) |
|---|---|
| Road (per tile) | 80 base metals, 20 basic organics |
| Ore processor | 7,000 base metals, 3,500 advanced metals, 500 rare earths |
| Warehouse | 5,000 base metals, 2,500 advanced metals, 1,000 basic organics |
| Pipeline (per tile) | 60 base metals, 20 advanced metals |
| Water pump | 3,400 base metals, 1,800 advanced metals, 200 rare earths |
| Water tanks | 4,000 base metals, 2,000 advanced metals, 1,500 basic organics |
| Greenhouse | 4,000 base metals, 2,000 advanced metals, 300 rare earths, 500 basic organics, 600 silicon (glazing) |
| Food storage | 3,200 base metals, 1,600 advanced metals, 1,200 basic organics |
| Living quarters | 3,400 base metals, 1,600 advanced metals, 100 rare earths, 1,500 basic organics |
| Parts depot | 4,000 base metals, 2,000 advanced metals, 800 basic organics |
| Fabrication shop | 5,000 base metals, 2,500 advanced metals, 200 rare earths |
| Mechanical shop | 4,500 base metals, 3,500 advanced metals, 300 rare earths |
| Electronics shop | 3,000 base metals, 3,000 advanced metals, 800 rare earths, 500 basic organics, 1,500 silicon, 100 precious metals |
| Assembly plant | 8,000 base metals, 4,000 advanced metals, 600 rare earths, 1,000 basic organics, 500 silicon |
| Harvester (assembly plant) | 1,800 base metals, 1,200 advanced metals, 200 rare earths; 15 parts (4 frames, 2 panels, 3 gearboxes, 3 hydraulics, 2 motors, 1 circuit board) |
| Transport (assembly plant) | 1,200 base metals, 600 advanced metals, 100 rare earths, 300 basic organics; 12 parts (3 frames, 3 panels, 2 gearboxes, 1 hydraulics, 2 motors, 1 circuit board) |
| Grader (assembly plant) | 1,400 base metals, 900 advanced metals, 100 rare earths; 12 parts (4 frames, 1 panel, 2 gearboxes, 3 hydraulics, 1 motor, 1 circuit board) |
| **Lander supplies at start** | 45,000 base, 20,000 advanced, 2,500 rare earths, 7,000 basic organics, 3,000 silicon, 100 precious metals; **parts**: 6 frames, 4 panels, 4 gearboxes, 3 hydraulics, 3 motors, 2 circuit boards (+30% on Easy) |

Costs follow what the ground holds: ore has about 1.7 base metals for each advanced metal, so
buildings ask for about 2 to 1, while research and upgrades run on advanced metals.

After the free starting kit, that's enough for a pump, tanks, a greenhouse, a food storage, a
parts depot, a fabrication shop, an assembly plant and some roads and pipes; the mechanical and
electronics shops need the first mined materials. The lander's parts pay for the first
upgrades or vehicles while the shops get going. (Saves started before this update keep their
own supplies.)
Hover over a tool to see its cost (red if you can't afford it).


* **Road (2)**: click or drag. Road tiles connect when they are at most 3 levels apart.
  A red link means the step is too steep. Roads can't go on water.
* **Ore processor (4)**: 3×3 tiles on flat ground (all tiles ground, same level). It holds
  10 ore units waiting and processes one every 10 s into 1,000 material units, split by the
  source tile's element distribution. It stores up to 15,000 material units. When storage is
  full it pauses, and you can **Trash** materials in its panel or move them to a warehouse.
* **Warehouse (5)**: 5×3 tiles on flat ground, stores 100,000 material units.
* **Harvester (8, ordered in the Vehicles tab)**: with it selected **right-click a ground tile** to dig
  that column. It goes next to the tile, digs 1 ore unit every 2 s, and when it carries 5
  units it drives to the nearest ore processor and unloads one unit at a time as space frees up.
  Then it goes back and keeps digging layer after layer until it reaches the bottom layer.
  It climbs or drops 1 level per step off road and up to 3 between road tiles. It moves 1.5 s per tile.
  **Preferred processor:** with a harvester selected, right-click an ore processor. The
  harvester unloads there when it has room. If it's gone, unreachable or its ore queue is
  full, the harvester goes to the nearest processor with room. When all of them are full,
  it waits at its preferred one and checks for another every 5 s.
* **Transport (9, ordered in the Vehicles tab)**: it drives on roads. It carries 3,000 units per trip and moves 3 s per
  road tile. **It does one kind of job per trip, never mixing cargo:**
  * **Materials**: from a processor whose edge touches the road to a warehouse with room. It
    waits for 3,000 units, or leaves with less once the processor has had no ore for 15 s.
  * **Organics**: basic and complex organics and nitrates from a warehouse to a greenhouse that
    lacks at least 500 of what the warehouses have, or sooner when it is short of an input for its
    next crop. Linked greenhouses count as one, even when a food storage leads the group. It only
    loads what that greenhouse still needs (minus what other transports are already bringing), from
    a warehouse that has some of it. If the neediest greenhouse can't be reached by road, it serves
    the next one. Anything left over goes back to a warehouse.
  * **Food**: from a greenhouse holding at least 1,500 food to a food storage with room.
  * **Balance**: from one warehouse to another (see Logistics below).
  * **Parts**: up to 40 finished machine parts from a machine shop to a parts depot with room
    (or from one depot to another to balance them).

  The job buttons in its panel set what it does: **Auto** (default) picks the most urgent
  job before each trip (a starving greenhouse first, then the fullest building; warehouse
  balancing only when there is nothing else to do), or lock it to Materials, Organics, Food,
  Quarters, Balance or Parts. A change takes effect after the current delivery.

  **Pickup facility:** select a transport and **right-click** an ore processor, warehouse,
  greenhouse, food storage or machine shop: it now collects **only there** (outlined in yellow while the
  transport is selected; its panel says "Picks up only at ..."). The job follows from the
  facility: processor = Materials (to a warehouse), warehouse = Organics (to the greenhouse it can
  reach that needs them most), greenhouse = Food (to food storage; to living quarters if storage is full),
  food storage = Quarters (to the quarters that needs food most), machine shop = Parts (to a
  parts depot). It takes whatever is there,
  without the usual minimum load. Right-click the same facility again, press **Any**, or pick a
  job button to go back to picking up anywhere. If the facility is bulldozed, it goes back to
  any.

  ![pickup facility](screenshot-pickup.png)

  **Logistics.**
  * **Drop cargo** (transport panel): the transport unloads into a building next to it that
    takes the load (a warehouse for materials, a greenhouse for organics, a food storage or living
    quarters for food). If none does, the load is dumped on the ground and lost. Either way the
    transport is free for a new job right away.
  * **Never stuck with a load.** A loaded transport that finds nowhere to deliver looks again
    every 3 s, and also takes other places: food goes to living quarters, else to a food storage;
    materials go to any warehouse with room. Warehouse room counts the loads already on their way,
    so transports are not all sent to the same last free space. After **2 minutes** with nowhere
    to go, it dumps the load ("A transport dumped its load" in the log); its panel counts down.
  * **Warehouse balancing.** Transports on Auto (when idle) or Balance carry materials from the
    fullest warehouse to the emptiest when they differ by more than 25 %. In a warehouse panel,
    **Wanted material** makes that warehouse gather that material from the others first (it is
    marked "wanted" in the list).
  * **Linked buildings.** Buildings that touch share their storage:
    * Touching **warehouses** are one warehouse: their capacity adds up, the panel shows the
      group's totals, and the group is open while any of them has workers. Touching **parts
      depots** work the same way for machine parts.
    * Touching **greenhouses** share their organics, water, food and workers, but each one runs
      its own growing cycle (as many greenhouses grow as the group has workers for).
    * A **food storage touching a greenhouse** becomes part of it: the food stays in the group
      (no trip to food storage), and transports take it straight to living quarters.
    * Touching **food storages** are one food storage: their capacity adds up and the food is
      shared. A chain of food storages touching a greenhouse joins that greenhouse's group too.
    The panels say "Linked with ..." and show the group's stock.

  ![logistics](screenshot-logistics.png)

  **Traffic.** Roads are two-way: transports driving towards each other pass. Only a unit
  going the same way, or one that has stopped, holds the next one up. Then:
  * Routes avoid traffic: a stopped unit counts like 8 extra tiles and a moving one like 2, so
    a longer road is taken when the short one is jammed, and a route is always found if the
    roads connect.
  * Behind a stopped unit for 1 s (4 s in a moving queue): an idle or waiting unit is asked to
    move over to a free tile; otherwise it looks for another way, even a longer one.
  * A transport loading at a processor or greenhouse leaves with what it has once others have
    been stuck behind it for a couple of seconds.
  * Two transports are not sent to pick up the same small load.
  * Last resort, so nothing stays jammed: after 8 s with no way around, the stopped unit pulls
    over and lets it squeeze past.
* **Pipe (3)**: click or drag. Pipes connect to neighbouring pipes, pumps, water intakes, ice boilers, ice drills, tank facilities and greenhouses,
  at any height difference, and can be laid on ground, ice or water. A road can be built over
  a pipe (and a pipe under a road). **Units can't cross a pipe tile unless it has a road.**
  Pipes under roads are hidden: press **P** (or the **Pipes** button in the top bar) to draw
  every pipeline on top of the roads (the road under it is dimmed). They are also shown while
  the pipeline tool is selected.

  ![pipes over roads](screenshot-pipes.png)
* **Water pump (6)**: 3 tiles, all on liquid water at the same level (anywhere on a lake or
  sea, not just the shore). Pumps 1 unit/s from its whole water body: every connected water
  tile at that level gives water in turn. When the top water layer of the body is used up,
  the level drops by one and every pump on it is destroyed (no refund). Rebuild it to continue.
  The pump panel shows how much of the top layer is left and roughly when the level will drop.
* **Ice boiler (I, Water tab)**: 3 tiles, all **ice** at the same height. It melts the ice of
  **its own 3 tiles only** (not the whole ice sheet), in turn, at 1.5 water units per second
  (1 ice unit gives 1 water unit), and sends the water down a pipeline to a tank facility like
  a pump. A tile that runs out stays in place (empty) while the others are melted; when **all
  3 tiles** are used up, they disappear (the ground drops by one) and the boiler is destroyed,
  with no refund: build a new one on fresh ice (or on the ice below, if there is more). An ice tile holds about 1,200 units, so a level 1 boiler lasts about
  40 minutes (about 3,600 water). Cost 2,600 base metals, 1,500 advanced metals, 300 rare
  earths; 2 workers (they come right after the pumps). Its panel shows the ice left under each
  tile and when all of it will be gone. This is the water source for moons, whose seas
  are frozen, and for icy ground on planets.

  ![ice boiler](screenshot-boiler.png)
* **Water intake and ice drill (Pockets tab)**: for a pond or an ice patch too small for a pump
  or a boiler. Each stands on **1 tile** and gives **half the water** of its big brother:
  * **Water intake**: 1 liquid water tile. Draws 0.5 unit/s from the whole water body, like a
    pump, and is destroyed the same way when the level drops. Cost 1,400 base metals, 700
    advanced metals, 80 rare earths; 1 worker, 6 kW, built in 25 s.
  * **Ice drill**: 1 ice tile. Melts 0.75 unit/s from the ice of its own tile only (about
    1,200 units, so a level 1 drill lasts about 27 minutes), then the tile disappears and the
    drill is destroyed. Cost 1,100 base metals, 600 advanced metals, 120 rare earths; 1 worker,
    12 kW, built in 25 s.

  They share their research with the big buildings: **Pumping** levels up both the pump and the
  intake, **Ice melting** both the boiler and the drill (same +rate per level, same level cap).
  The research window shows those rows as "Pump + intake" and "Boiler + ice drill", counts both
  kinds, and its **Upgrade all** upgrades both. Many small sources cost more workers and
  pipelines for the same water than one pump or boiler, so they are for pockets, not lakes.
* **Water tanks (7)**: 5 tiles on flat ground, hold 100,000 water units. A pump sends its water
  through the pipeline to the nearest connected tank facility with room. Water travels
  1 pipeline tile per second, so a 20-tile pipe delivers 1 unit/s, starting 20 s after the pump
  starts. If no tank is connected, or the tanks are full, the pump stops.
* **Greenhouse (0)**: 4×2 tiles on flat ground. Every 30 s it turns **250 basic organics +
  50 complex organics + 40 nitrates + 30 water into 150 food** (the nitrates are the
  fertiliser). It holds up to 3,000 basic and 600 complex organics, 480 nitrates, 300 water and
  3,000 food. It needs:
  * a **pipeline to a water tank facility**: it draws water from the nearest connected tank
    that has water, at up to 2 units/s, travelling 1 pipeline tile per second (30 water per
    cycle is 1 unit/s, about the output of one pump);
  * a **road to a warehouse** (organics and nitrates come in) and **to a food storage** (food goes out),
    served by transports.

  Its panel shows the cycle, its stock and what it lacks; the label over it says "growing",
  "needs water", "needs organics", "needs nitrates" or "food full". When the food is full it pauses.
* **Food storage (F)**: 3×2 tiles on flat ground, holds 50,000 food. It stores food only (no
  materials), and warehouses store no food. The colony stock panel shows the total food.
  Food has no use yet (colonists will eat it later). One greenhouse fills a storage in about
  2.8 hours.
* **Bulldoze (X)**: removes a building (and its stock), a road, or a pipe (road first if both).
* **Units never overlap.** A unit can't be placed on another one. A unit that finds its way
  blocked waits, and after 2 s looks for another route.
* **Grader (B, ordered in the Vehicles tab)**: levels the ground during play. Crew of 3. It drives off road like a harvester.
  With it selected, **right-click a dry ground tile**: that tile's height becomes the target,
  and the grader brings the area around it to that height. Pick the area size in its panel:
  1, 7, 19 (default) or 37 tiles. It parks just outside the area and changes one tile by one
  height step every 4 s (faster at higher levels): high tiles are cut and the cut ground is
  carried as **fill** (up to 10 tiles' worth, more at higher levels) to raise low tiles. When
  nothing in the area is high, it takes fill from higher ground just outside the area. Tiles
  under roads, pipelines, buildings or units, and water, are left alone. **Ice**: the grader
  can fill over a low ice tile (it gets covered with ground and becomes buildable ground), but
  it never cuts or moves ice, so ice above the target height is left as it is. The area is
  outlined on the map: orange tiles are still off, green ones are at the target height.
  The cut ground is not harvested (no ore).

  ![grader](screenshot-grader.png)
* An orange **!** over a unit means it is waiting. Select it to see why.

## Production chain: machine parts and vehicles

The chain is **ore → materials → machine parts → vehicles**:

* **Ore processors** turn ore into materials (warehouses store them).
* **Machine shops** turn materials into **machine parts**, which are kept in **parts depots**
  (warehouses hold no parts, depots hold no materials).
* **Assembly plants** turn materials and parts into **vehicles**.
* Parts are also needed to **upgrade** buildings and vehicles, to build the big plants
  (combustion plant, fission and fusion reactors, launcher, converter), and they can be
  **exported by rocket** for victory points. **Research needs no parts.**

| Part | Made by | Recipe (material units) | Time | Export points per rocket (60 parts) |
|---|---|---|---|---|
| Structural frame | Fabrication shop | 120 base metals, 30 advanced metals | 6 s | 24 |
| Hull panel | Fabrication shop | 60 base metals, 30 advanced metals, 30 basic organics, 50 silicon | 8 s | 36 |
| Gearbox | Mechanical shop | 50 base metals, 80 advanced metals | 10 s | 36 |
| Hydraulics | Mechanical shop | 40 base metals, 50 advanced metals, 15 complex organics | 10 s | 36 |
| Electric motor | Electronics shop | 50 base metals, 30 advanced metals, 25 rare earths | 12 s | 42 |
| Circuit board | Electronics shop | 10 rare earths, 10 basic organics, 40 silicon, 6 precious metals | 15 s | 72 |

* **Machine shops** (Shops tab): fabrication shop (3×3, 4 workers, 30 kW), mechanical shop
  (3×3, 4 workers, 35 kW), electronics shop (3×2, 5 workers, 40 kW). Each makes the two parts
  of its group, one at a time; the materials are taken from the colony stock when a part is
  started. In its panel pick one part, or **Auto** (whichever of the two the colony has fewer
  of). Finished parts wait in the shop (up to 40, then it pauses) until a transport on the
  **Parts** job takes them to a parts depot, so a shop needs a road to a depot. Its label and
  panel say what it is making or why it is stopped (no materials, full, no workers, no power,
  or a switch turned off: see **Building switches**).
* **Parts depot** (Storage tab): 4×2 tiles, 2 workers, 5 kW, holds 2,000 parts.
* **Assembly plant** (Vehicles tab): 4×3 tiles, 6 workers, 50 kW. It builds one vehicle at a
  time from an **order list** of up to 9: harvester 90 s, transport 60 s, grader 75 s (10%
  more per level). The materials and parts are taken when a vehicle is started, so orders wait
  ("waiting for parts") until the stock has them. The finished vehicle drives out onto a free
  road tile next to the plant (or any free tile beside it), and the log says so. In its panel:
  the vehicle in progress with **Cancel** (full refund), the list with an **x** per order, and
  order buttons. The Vehicles tab also has **Order** cards that send the order to the least
  busy plant, at the level chosen with comma / period; keys 8, 9 and B open that tab.
  Bulldozing a plant refunds the vehicle in progress.

**Upgrades need parts.** On top of the materials, a building upgrade to level 2 needs a few
parts (for example an ore processor: 4 frames, 4 gearboxes, 2 hydraulics, 3 motors, 1 circuit
board; a warehouse: 6 frames, 4 panels, 1 motor), 25% more for each level after that (×3 at
level 10). A vehicle upgrade needs half the vehicle's own parts, scaled the same way. A new
building or vehicle placed at a higher level pays the parts of every upgrade up to it.
The upgrade button and the research window list the parts.

**New materials.** Ore now also holds **silicon** (about 10% of the ground: solar cells,
glazing, panels and circuit boards), **precious metals** (about 1%, deeper down: circuit
boards and the electronics shop) and **radioactives** (about 1%, deeper down: fission fuel).
They show in the stock, the inspector, the element overlay (O) and as surface specks: pale
silicon flakes, gold nuggets and green radioactive pits.

## Power

![power plants](screenshot-power.png)

Most buildings need **power** as well as workers: without either, they stop. A building's
**Power** switch takes it off the grid by choice (see **Building switches**). The **lander's
generator gives 240 kW** for the whole game, enough for a first base (living quarters, a
pump or an ice boiler, tanks, a greenhouse, food storage, a warehouse, one ore processor, a
parts depot, one machine shop and an assembly plant).
Beyond that, build power plants.

| Building | Uses |
|---|---|
| Ore processor | 40 kW |
| University | 30 kW |
| Assembly plant | 50 kW |
| Electronics / mechanical / fabrication shop | 40 / 35 / 30 kW |
| Greenhouse | 25 kW |
| Ice boiler | 30 kW |
| Ice drill | 12 kW |
| Living quarters, water pump | 15 kW |
| Food storage | 10 kW |
| Warehouse, parts depot | 5 kW |
| Water intake | 6 kW |
| Water tanks | 2 kW |
| Material converter | 150 kW |
| Space launcher | 200 kW |

Use grows with the level like everything else. When there is not enough power, the least vital
buildings stop first: living quarters, water, food, then processors, warehouses, parts
depots, assembly plants, machine shops, universities, converters and launchers last.

| Plant | Unlocked by | Size, workers | Power | Strengths and weaknesses |
|---|---|---|---|---|
| Solar array | start | 3×2, none | up to 40 kW | Free, but only by day (a day is 10 min, the colony lands at dawn); 25% weaker on planets (air), weaker towards the poles |
| Wind turbine | Water pump 3 | 1 tile, none | up to 25 kW | Free, day and night, but gusty; **planets only**; higher ground gets more wind |
| Battery bank | Water tanks 2 | 3 tiles, none | stores 5 kWh, 50 kW in or out | Stores spare solar and wind power for the night |
| Combustion plant | Ore processor 2 | 3×2, 4 workers | 100 kW | Steady, but burns up to 1.5 basic organics/s (only as much as needed) |
| Fission reactor | Ore processor 6 | 3×3, 10 workers | 500 kW | Big and steady; burns 0.02 radioactives/s and needs 1 water/s cooling by pipeline |
| Fusion reactor | Research methods 9 | 7 tiles, 12 workers | 2,000 kW | Huge, needs only 0.5 water/s by pipeline; very expensive |

Free power (lander, sun, wind) is used first, then fuel plants burn only what is still needed,
then the batteries. Spare free power charges the batteries. Power plants have one level: build a
better kind instead of upgrading. A gold ring in the technology tree marks a technology that
unlocks a building (with its picture). The top right of the map shows power used / needed and day or night; each
plant's label shows its output or why it gives none ("Night", "No fuel", "No water"...); a
building without power says "no power".

## Victory points

Before landing, choose how many **victory points** win the game (100, 250, 500 or 1,000;
250 by default). You get points:

* **10 points for every 100 people** in the colony (the first time each hundred is reached);
* **by exporting materials or machine parts** to other planets with a space launcher.

Reaching the target shows a victory banner, but **the game goes on**. The points and the target
are on the top right of the map and in the colony panel.

**Space launcher** (Export tab, needs Research methods 6): 3×3 tiles, 10 workers, 200 kW.
It prepares a rocket in 3 minutes using 2,000 water as propellant (by pipeline from water
tanks), then sends **5,000 units** of one material, or **60 machine parts** of one kind, from
the colony stock. Points per rocket: base metals 5, advanced metals 10, rare earths 25, basic
organics 5, complex organics 15, nitrates 10, silicon 10, precious metals 100, radioactives 50;
parts 24 (frames) to 72 (circuit boards), see **Production chain**. Parts are worth more than
the materials in them, so a working shop line is the best way to score. In its panel pick the
payload, or **Auto** (the one worth the most that the colony has a full load of).

![space launcher](screenshot-launcher.png)

**Material converter** (Export tab, needs Research methods 6): 3×2 tiles, 6 workers,
150 kW. Pick a material **from** and a material **to** in its panel. Every 10 s it takes 1,000
units of the first from the colony stock and gives back the second, worth **half** the value
(value = export points). For example 1,000 base metals give 100 rare earths, and 1,000 rare
earths give 2,500 base metals.

## Construction

Every building, road tile and pipeline tile is built over time by **construction crews**
(except the starting kit, which lands ready). The cost is paid when you place it.
The colony has **1 crew** (the lander's) **plus 1 for every 5 people without a job**, so
spare people speed up building. Crews take the sites **oldest first**, one site each.

| Work (level 1) | Time |
|---|---|
| Road tile / pipeline tile | 4 s / 3 s |
| Water intake, ice drill | 25 s |
| Water pump, ice boiler | 40 s |
| Water tanks, food storage | 45 s |
| Ore processor, greenhouse | 60 s |
| Living quarters | 75 s |
| Warehouse | 90 s |
| University | 120 s |
| Parts depot / fabrication shop / mechanical shop | 60 s / 90 s / 100 s |
| Electronics shop / assembly plant | 120 s / 150 s |
| Wind turbine / solar array, battery bank | 20 s / 30 s |
| Combustion plant / converter | 60 s / 150 s |
| Fission reactor / launcher / fusion reactor | 300 s / 400 s / 480 s |

Each level adds 10% to the time (level 10: ×1.9). An upgrade takes 40% of the new level's
time. A building site shows a scaffold that rises as the work goes on, with "building 45%"
or "waiting for a crew" over it; road and pipeline tiles show a dashed outline that fills.
Units can't drive through a building site. Click a site to see its progress; **Cancel** (or
bulldozing it) gives back everything paid, since nothing was built yet. The colony panel shows
how many sites and crews are at work. A finished site becomes the building and is selected
if the site was.

If the ground changes under a site before it is finished (a pump site whose water dropped),
the work stops and the materials go back to the stock.

At the start (Medium: 35 people, 19 of them working in the starting kit) there are 4 crews.

**A tested opening.** One pump gives 60 water a minute and the colonists drink 42 of it first,
so **build two pumps** (or a pump and an ice boiler) or the greenhouse gets no water. A bot
playing this order on a flat landing zone with a lake 25 tiles away (the code is not part of
the game) had no deaths on Easy and Medium and got all three machine shops running by about 10
and 15 minutes. Hard is a real fight: about 10 colonists die in the first 13 minutes (the
second transport's crew leaves few people for the rest), then the colony recovers and reaches
50 people at about 40 minutes. The order:
the starting kit with the harvester digging an
organics-rich tile, then the road between the kit and the greenhouse, two pumps, tanks, the
greenhouse and the pipeline; once food reaches the quarters, a parts depot, a fabrication shop
and an assembly plant (order a second transport with the lander's parts at once), then food
storage, the mechanical shop and the electronics shop.

![construction](screenshot-construction.png)

## Controls

| Action | Keys / mouse |
|---|---|
| Rotate the view | Q / E (30° steps), or the < > buttons. R resets |
| Move the view | WASD / arrows, or drag with the right or middle mouse button (Shift = faster) |
| Zoom | Mouse wheel, + / - |
| Recenter | C or Home |
| Select a tile | Left click |
| Surface / layer view | L or Tab |
| Layer down / up | [ / ] (or Page Down / Page Up) |
| Element overlay | O (Shift+O goes backwards) |
| Grid | G |
| Building labels on / off | N (or the **Labels** button in the top bar; the selected building keeps its label) |
| Pipelines over roads (saved game) | P |
| Height colours | H |
| Terrain tools (map, before playing) | 1 inspect, 2 raise, 3 lower, 4 flatten, 5 smooth; comma / period brush size; Ctrl+Z undo |
| Turn the building being placed | R (Shift+R back); R resets the view when no building is selected |
| Level of new buildings and units | comma / period (up to what is researched) |
| Build tools (saved game) | 1 select, 2 road, 3 pipe, 4 processor, 5 warehouse, 6 pump, 7 water tanks, 0 greenhouse, F food storage, V living quarters, U university, I ice boiler, X bulldoze; 8, 9 and B open the Vehicles tab (harvester, transport, grader; placed directly only in the starting kit). The Pockets, Energy, Plants, Shops, Export buildings, the parts depot and the assembly plant have no key: pick them in their tab |
| Research window | K (Esc closes it) |
| Send selected harvester to dig | Right-click a tile |
| Level the ground with the selected grader | Right-click a tile (its height is the target) |
| Set the harvester's preferred processor | Right-click an ore processor |
| Make the selected transport pick up only at a facility | Right-click it (again to clear) |
| Pause / speed | Space / T (1x, 2x, 4x) |
| Remove selected unit | Delete |
| Save (saved game) | F5 (also when leaving the map) |
| Cancel tool / back to menu | Esc |
| FPS counter | F3 |
| Textures on / off | F4 |
| Pre-rendered graphics on / off | F6 |

## Building the game

The game needs a C++17 compiler, CMake 3.16 or newer, and Git. The first time you configure
it, CMake downloads raylib 5.5 and builds it, which takes about a minute. After that, only
the game is rebuilt. The `maps/` and `saves/` folders are created next to the executable,
and the build copies `assets/` there too. So you can move or zip that folder and the game
still works.

The steps are the same on every system:

1. Install the tools.
2. Get the code: `git clone https://github.com/Eiyokami/colony-planner.git`, then
   `cd colony-planner`.
3. Configure, build and run.

By default the game uses OpenGL 2.1, which runs on almost any GPU from the last 15 years.
On a newer GPU you can use OpenGL 3.3 instead: add `-DCOLONY_GL_VERSION=3.3` to the first
`cmake` command. If you change this later, delete the `build` folder first.

### Debian / Ubuntu (and Linux Mint, Pop!_OS...)

```
sudo apt install build-essential cmake git libx11-dev libxrandr-dev libxinerama-dev \
     libxcursor-dev libxi-dev libgl1-mesa-dev
cmake -S . -B build
cmake --build build -j
./build/colony
```

Fedora: `sudo dnf install gcc-c++ cmake git libX11-devel libXrandr-devel libXinerama-devel
libXcursor-devel libXi-devel mesa-libGL-devel`. Arch: `sudo pacman -S base-devel cmake git
libx11 libxrandr libxinerama libxcursor libxi mesa`. Then build with the same commands.

### macOS (Intel and Apple Silicon)

Intel and Apple Silicon Macs use the same steps. CMake builds for the Mac you are on: x86_64
on Intel, arm64 (native, no Rosetta) on Apple Silicon.

1. Install Apple's command line tools (compiler and Git): `xcode-select --install`
2. Install CMake, either with [Homebrew](https://brew.sh) (`brew install cmake`) or from
   [cmake.org](https://cmake.org/download/).
3. Build and run:

```
cmake -S . -B build
cmake --build build -j
./build/colony
```

To build one app that runs on both kinds of Mac, add
`-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` to the first `cmake` command. macOS marks OpenGL
as deprecated but still supports it, so you may see deprecation warnings while it builds.
They are harmless. A game you built yourself is not blocked by Gatekeeper.

### ARM Linux (Raspberry Pi and other boards)

Use a 64-bit desktop system, such as Raspberry Pi OS (Bookworm) or Ubuntu for ARM. The
packages and commands are the same as for Debian:

```
sudo apt install build-essential cmake git libx11-dev libxrandr-dev libxinerama-dev \
     libxcursor-dev libxi-dev libgl1-mesa-dev
cmake -S . -B build
cmake --build build -j2
./build/colony
```

* **Raspberry Pi 4, 400 and 5:** these work well. Their Mesa driver supports OpenGL 2.1, so
  keep the default OpenGL setting.
* **Raspberry Pi 3 and older:** the game may run, but slowly. Use a smaller map, and turn the
  textures off with F4.
* **Memory:** `src/main.cpp` is large, and compiling it needs about 1 GB of memory. On a board
  with 2 GB or less, build with `-j1`, and add swap if the compiler is killed.
* **Desktop:** the game opens an X11 window. On a Wayland desktop, such as Bookworm's default,
  it runs through XWayland without extra setup.

### Windows

**With Visual Studio (recommended)**

1. Install [Visual Studio 2022 Community](https://visualstudio.microsoft.com/vs/community/)
   with the **Desktop development with C++** workload. This includes the compiler and CMake.
2. Install [Git for Windows](https://git-scm.com/download/win).
3. Open **Developer PowerShell for VS 2022** from the Start menu, go to the game folder, and
   run:

```
cmake -S . -B build
cmake --build build --config Release
.\build\Release\colony.exe
```

Visual Studio puts the executable in `build\Release\`, so the `maps`, `saves` and `assets`
folders are there too. The game opens without a console window. You can also open the
folder in Visual Studio (**File > Open > Folder**), pick `colony.exe` as the startup item,
and press F5.

On a Windows on ARM PC, add `-A ARM64` to the first `cmake` command to build a native ARM64
version.

**With MSYS2 (MinGW, a lighter option)**

1. Install [MSYS2](https://www.msys2.org), then open the **MSYS2 UCRT64** terminal.
2. Install the tools, then build and run:

```
pacman -S --needed git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
cmake -S . -B build -G Ninja
cmake --build build
./build/colony.exe
```

### Troubleshooting

* **"Could not find X11" or a missing `Xrandr` / `Xinerama` header (Linux):** install the
  `-dev` packages listed above, delete `build/`, and configure again.
* **The first configure fails while downloading:** CMake fetches raylib from GitHub. Check
  your internet connection or proxy, then run the first `cmake` command again.
* **The window is black, or it says it can't create an OpenGL context:** update your graphics
  driver. If you configured with `-DCOLONY_GL_VERSION=3.3`, go back to the default 2.1.
* **Starting over:** delete the `build` folder. Your maps and saves are kept in
  `build/maps` and `build/saves`, so copy them somewhere else first.

## File format (`.cpmap` / `.cpsave`)

Little-endian binary: an 8-byte magic `CPLNMAP\0`, a version, a header (body type,
seed, size, layer count, height range, water level, name, source map), then
DEFLATE-compressed tile data with 21 bytes per tile (material, units, 9 × element
per-mille; map version 3, version 1-2 maps have 6 elements), then a game-state block. Water per-mille = 1000 minus the elements. Maps have
an empty game block. Saves use `kind = 1`, and their block holds the roads, buildings
(stock, ore queue, level) and units (position, dig target, cargo, level). Game data
version 4 adds the levels (older saves load with every level at 1); version 5 adds food
(stock in greenhouses and food storages, transport food cargo, job and job setting);
version 6 adds each building's rotation; version 7 adds people (residents, births, deaths,
difficulty, landing); version 8 adds research (technologies done, the one in progress and the
points spent on each). Version 9 adds each transport's pickup facility. Version 10 has 10 levels (older levels
are converted), the research list for 99 technologies, the research materials still owed, and the
grader's area and fill. Version 11 adds the ice boiler (one more research row: older research
is moved to the right rows) and the construction sites in progress. Version 12 adds power (battery charge, fuel burnt),
the launcher and converter settings, and the victory points (points, target, exports). Version 13 adds
the transport balancing trip (where it loaded and what), and the warehouse's wanted material. Version 14 adds
the machine parts (in shops, depots, transports, the lander and the exports), the shop and
assembly settings and order lists, and the starting kit placed so far. Version 15 adds each
building's production, power and staffing switches. The research fields of the parts depot, the
machine shops and the assembly plant come after the older ones in the research list, so older
saves keep their research as it was. Version 1, 2 and 3 maps and
older saves still load (map version 5 gives each ground tile a random 37-142 ore units; version 4 had 40 and older
versions 1,200: those tiles keep the same share left of their new random amount): the three new elements are taken out of the old ones (silicon from base
metals and basic organics, precious metals from advanced metals, radioactives from rare earths),
so old maps get them too. A 200×200 planet is about 8 MB, and a 120×120 planet about 3 MB.

## Generation rules (current reading of the spec)

* Heights are rescaled so the lowest column has the minimum height and the highest
  column has the maximum (asteroid 4-8, moon 10-24, planet 18-42).
* Water: one level per map (moon 12-15, planet 20-24). Moon water is frozen. Planet
  water is liquid, with ice near the poles and on the highest peaks. Asteroids have
  small underground ice pockets only.
* Ground tile: **37 to 142 ore units**, picked at random for each tile when it is created (89 on average, 37,000-142,000 material units once processed). The amount is fixed by the map seed, so the same seed gives the same tiles. Raising ground with the terrain tools also gives each new tile a random amount. The nine elements add up to 100%, and the mix is the
  same throughout the tile. Metals, precious metals and radioactives get richer with depth
  and organics near the
  surface; silicon is the same at every depth. On a planet the ground is about 28% base metals,
  18% advanced metals, 6% rare earths, 25% basic organics, 2% complex organics, 7.5% nitrates,
  10.5% silicon, 1% precious metals and 1% radioactives.
  Every tile's mix differs, with regional richer and poorer zones.
* Ice/water tile: about 1,200 units (1,160-1,240), with 92-99.9% water and the rest elements.
* **Why 37 to 142 ore units:** a level 1 ore processor takes one ore unit every 10 s, so it empties
  an average tile in about 15 minutes (6 to 24 minutes), and a harvester digs one in about 3
  minutes. A colony growing to five or six processors at middle levels digs roughly 600 to 1,100
  tiles in 24 hours of play: deep shafts and pits that change the landscape, with some tiles
  that go fast and some that last. (Tiles once held 1,200 units, so a whole day barely took a
  hundred.) Materials per ore unit did not change, so the economy runs at the same speed.
  The inspector shows the units left in a tile. Maps and saves made before keep the same share
  of each tile left, applied to that tile's new random amount; water and ice did not change.
* Layer 0 is bedrock: it can't be harvested and never disappears.
* **Flat building areas**: after the heights are made, the generator adds level areas on dry
  land, away from the poles and the snowy peaks: one larger landing zone nearest the middle of
  the map (radius 9 tiles on planets, 8 on moons, 4 on asteroids) and more areas of radius 5-7
  (moons 4-6, asteroids 3-4), about one per 1,100 tiles (asteroids: per 500). Each one is
  set to the middle height of the ground it covers (at least one step above the sea), has a
  ragged edge, blends into the land around it over 4 tiles, and its surface is bare ground
  (no ice). On test maps this multiplies the room for 3×3 buildings by 4 to 10 on planets and
  moons.

  ![flat areas, height colours](screenshot-flat-areas.png)

## Fonts

`assets/fonts` holds Titillium Web (UI text) and Audiowide (title), both under the SIL Open
Font License (licence files included). The build copies `assets/` next to the executable.
If the fonts are missing, the game falls back to raylib's built-in font.

## Code layout

* `src/map.hpp`, `src/map.cpp`: tile data, generator, save/load. These have no
  graphics code, so they can be reused by the future simulation.
* `src/sim.hpp`, `src/sim.cpp`: roads, buildings, units, pathfinding and the simulation.
  All the numbers (capacities, speeds) are at the top of `sim.hpp`; the costs, part recipes,
  upgrade parts and the starting kit are tables at the top of `sim.cpp`. The production chain
  is in `UpdateShop`, `UpdateAssembly`, `OrderUnit` and the `JOB_PARTS` transport job; the
  landing is `PlaceKit` / `UndoKit` / `Land`. The technology tree (fields, links, and the name of every technology in
  `TTITLE`) is generated at start in `sim.cpp`; the window is `DrawTechWindow` in `main.cpp`.
* `src/main.cpp`: menu, isometric hex renderer, camera, picking, tools and the inspector panel.

## License

Colony Planner is under the **PolyForm Noncommercial License 1.0.0** (see `LICENSE`). You may
play it, share it, fork it and change it for any noncommercial purpose: personal use, study,
hobby projects, and use by charities, schools and public bodies. Anyone who shares a copy or a
fork must pass on the license and the copyright notice. Selling it, or using it for
commercial purposes in any other way, needs the author's permission. The fonts keep their own SIL Open
Font License and raylib its zlib license.
