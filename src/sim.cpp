// Colony Planner: buildings, roads, mobile units and their simulation.
#include "sim.hpp"

#include <cmath>
#include <functional>
#include <algorithm>
#include <cstdlib>
#include <queue>

const BuildingSpec BSPEC[B_TYPE_COUNT] = {
    {"Ore processor", 3, 3, PROC_MAT_CAP, 0, {}, 5},
    {"Warehouse", 5, 3, WH_MAT_CAP, 0, {}, 2},
    {"Water pump", 0, 0, 0, 3, {{0, 0}, {1, 0}, {0, 1}}, 2},
    {"Water tanks", 0, 0, 0, 5, {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {-1, 1}}, 1},
    {"Greenhouse", 4, 2, GH_BASIC_CAP + GH_COMPLEX_CAP + GH_NITRATE_CAP, 0, {}, 4},
    {"Food storage", 3, 2, FOOD_CAP, 0, {}, 2},
    {"Living quarters", 0, 0, 0, 7, {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {-1, 1}, {0, -1}, {1, -1}}, 2},
    {"University", 3, 3, 0, 0, {}, 8},
    {"Ice boiler", 0, 0, 0, 3, {{0, 0}, {1, 0}, {0, 1}}, 2},
    {"Solar array", 3, 2, 0, 0, {}, 0},
    {"Battery bank", 0, 0, 0, 3, {{0, 0}, {1, 0}, {0, 1}}, 0},
    {"Combustion plant", 3, 2, 0, 0, {}, 4},
    {"Wind turbine", 0, 0, 0, 1, {{0, 0}}, 0},
    {"Fission reactor", 3, 3, 0, 0, {}, 10},
    {"Fusion reactor", 0, 0, 0, 7, {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {-1, 1}, {0, -1}, {1, -1}}, 12},
    {"Space launcher", 3, 3, 0, 0, {}, 10},
    {"Material converter", 3, 2, 0, 0, {}, 6},
    {"Parts depot", 4, 2, 0, 0, {}, 2},
    {"Fabrication shop", 3, 3, 0, 0, {}, 4},
    {"Mechanical shop", 3, 3, 0, 0, {}, 4},
    {"Electronics shop", 3, 2, 0, 0, {}, 5},
    {"Assembly plant", 4, 3, 0, 0, {}, 6},
    {"Water intake", 0, 0, 0, 1, {{0, 0}}, 1},
    {"Ice drill", 0, 0, 0, 1, {{0, 0}}, 1},
};
// kW drawn at level 1 while working
const float POWER_USE[B_TYPE_COUNT] = {40, 5, 15, 2, 25, 10, 15, 30, 30, 0, 0, 0, 0, 0, 0, 200, 150,
                                       5, 30, 35, 40, 50, 6, 12};
//                                  base adv rare borg corg nitr sili prec radi
const float VP_PER_1000[E_COUNT] = {1, 2, 5, 1, 3, 2, 2, 20, 10};
// seconds of construction at level 1 (each level adds 10%)
const float BUILD_TIME[B_TYPE_COUNT] = {60, 90, 40, 45, 60, 45, 75, 120, 40, 30, 30, 60, 20, 300, 480, 400, 150,
                                        60, 90, 100, 120, 150, 25, 25};
const int UNIT_STAFF[U_TYPE_COUNT] = {6, 4, 3};
const float ASSEMBLY_TIME[U_TYPE_COUNT] = {90, 60, 75};
const KitItem KIT[KIT_COUNT] = {{TK_BUILDING, B_QUARTERS}, {TK_BUILDING, B_PROCESSOR}, {TK_BUILDING, B_WAREHOUSE},
                                {TK_UNIT, U_HARVESTER}, {TK_UNIT, U_TRANSPORT}, {TK_UNIT, U_TRANSPORT}};

const char* PART_NAME[P_COUNT] = {"Structural frames", "Hull panels", "Gearboxes", "Hydraulics", "Electric motors", "Circuit boards"};
const char* PART_SHORT[P_COUNT] = {"Frames", "Panels", "Gearboxes", "Hydraulics", "Motors", "Circuits"};
const float PART_TIME[P_COUNT] = {6, 8, 10, 10, 12, 15};
const float PART_VP[P_COUNT] = {0.4f, 0.6f, 0.6f, 0.6f, 0.7f, 1.2f};  // 2 to 4.5 times what their materials are worth
//                                    base  adv rare borg corg nitr sili prec radi
const Cost PART_RECIPE[P_COUNT] = {
    {{120, 30, 0, 0, 0, 0, 0, 0, 0}},     // structural frames: beams and trusses
    {{60, 30, 0, 30, 0, 0, 50, 0, 0}},    // hull panels: metal skin, glass and a polymer layer
    {{50, 80, 0, 0, 0, 0, 0, 0, 0}},      // gearboxes: hardened alloys
    {{40, 50, 0, 0, 15, 0, 0, 0, 0}},     // hydraulics: cylinders, seals and fluid
    {{50, 30, 25, 0, 0, 0, 0, 0, 0}},     // electric motors: windings and rare earth magnets
    {{0, 0, 10, 10, 0, 0, 40, 6, 0}},     // circuit boards: silicon chips, gold contacts, resin
};
const DifficultySpec DIFFICULTY[3] = {
    {"Easy", 40, 12.0f, 130},
    {"Medium", 35, 6.0f, 100},
    {"Hard", 30, 5.0f, 100},
};
//                            base   adv  rare  borg  corg  nitr  sili  prec  radi   then machine parts:
//                                                                                     frame panel gear hydr motor circ
const Cost BUILDING_COST[B_TYPE_COUNT] = {
// Balanced to the ground: ore holds about 1.7 base metals for each advanced metal,
// so buildings ask for roughly 2 to 1, and research and upgrades use advanced metals.
    {{7000, 3500, 500, 0, 0, 0}},      // ore processor
    {{5000, 2500, 0, 1000, 0, 0}},     // warehouse (domes: metal frame + polymer panels)
    {{3400, 1800, 200, 0, 0, 0}},      // water pump
    {{4000, 2000, 0, 1500, 0, 0}},     // water tanks (polymer liners)
    {{4000, 2000, 300, 500, 0, 0, 600}}, // greenhouse (frame, grow lights, glass glazing)
    {{3200, 1600, 0, 1200, 0, 0}},     // food storage (insulated silos)
    {{3400, 1600, 100, 1500, 0, 0}},   // living quarters (the first one is free)
    {{6000, 3500, 600, 1500, 0, 0}},   // university (labs need advanced metals and rare earths)
    {{2600, 1500, 300, 0, 0, 0}},      // ice boiler (heaters and condensers)
    {{1500, 800, 200, 0, 0, 0, 1200}}, // solar array (silicon cells)
    {{2000, 1500, 800, 0, 0, 0}},      // battery bank
    {{4200, 2300, 200, 0, 0, 0}, {0, 0, 2, 2, 0, 0}},  // combustion plant
    {{1200, 700, 100, 0, 0, 0}},       // wind turbine
    {{22000, 12000, 2000, 0, 0, 1500, 1000, 0, 1500}, {20, 10, 0, 10, 10, 15}},     // fission reactor (fuel load)
    {{50000, 30000, 8000, 0, 3000, 5000, 3000, 500, 0}, {40, 30, 0, 20, 20, 40}},   // fusion reactor
    {{30000, 12000, 3000, 2000, 0, 3000, 2000, 200, 0}, {30, 20, 10, 10, 10, 20}},  // space launcher
    {{15000, 6000, 2000, 1000, 500, 1000}, {0, 0, 5, 5, 5, 10}},                   // material converter
    {{4000, 2000, 0, 800}},                     // parts depot (racks and a crane)
    {{5000, 2500, 200, 0}},                     // fabrication shop (press, welding line)
    {{4500, 3500, 300, 0}},                     // mechanical shop (lathes, mills)
    {{3000, 3000, 800, 500, 0, 0, 1500, 100}},  // electronics shop (clean room)
    {{8000, 4000, 600, 1000, 0, 0, 500}},       // assembly plant
    {{1400, 700, 80, 0, 0, 0}},                 // water intake (a small pump on a float)
    {{1100, 600, 120, 0, 0, 0}},                // ice drill (a heated drill head)
};
// Machine parts an upgrade to level 2 needs (x1.25 for level 3 ... x3 for level 10), for the
// buildings with levels; the others have one level.
//                                         frame panel gear hydr motor circ
const Cost UPGRADE_PARTS[B_TYPE_COUNT] = {
    {{}, {4, 0, 4, 2, 3, 1}},   // ore processor: crushers and conveyors
    {{}, {6, 4, 0, 0, 1, 0}},   // warehouse
    {{}, {1, 0, 2, 3, 2, 1}},   // water pump
    {{}, {3, 4, 0, 1, 0, 0}},   // water tanks
    {{}, {3, 4, 0, 1, 0, 2}},   // greenhouse
    {{}, {3, 3, 0, 0, 1, 1}},   // food storage
    {{}, {4, 5, 0, 0, 0, 2}},   // living quarters
    {{}, {3, 2, 0, 0, 0, 5}},   // university
    {{}, {1, 1, 0, 2, 1, 1}},   // ice boiler
    {}, {}, {}, {}, {}, {}, {}, {},   // power plants, launcher, converter: one level
    {{}, {4, 2, 0, 1, 1, 1}},   // parts depot: racks and cranes
    {{}, {5, 1, 2, 2, 2, 1}},   // fabrication shop
    {{}, {3, 1, 4, 2, 2, 1}},   // mechanical shop
    {{}, {2, 2, 1, 0, 2, 4}},   // electronics shop
    {{}, {6, 2, 3, 3, 3, 2}},   // assembly plant
    {{}, {1, 0, 1, 1, 1, 0}},   // water intake (Pumping)
    {{}, {1, 0, 0, 1, 1, 1}},   // ice drill (Ice melting)
};
// Vehicles are made by assembly plants: materials and machine parts
const Cost UNIT_COST[U_TYPE_COUNT] = {
    {{1800, 1200, 200, 0, 0, 0}, {4, 2, 3, 3, 2, 1}},    // harvester
    {{1200, 600, 100, 300, 0, 0}, {3, 3, 2, 1, 2, 1}},   // transport
    {{1400, 900, 100, 0, 0, 0}, {4, 1, 2, 3, 1, 1}},     // grader
};
const Cost ROAD_COST = {{80, 0, 0, 20, 0, 0}};   // metal mesh bound with an organic binder
const Cost PIPE_COST = {{60, 20, 0, 0, 0, 0}};
// The starting kit (living quarters, ore processor, warehouse, harvester, transport) is free;
// the supplies pay for the survival chain and the first steps of the production chain.
const int64_t START_SUPPLIES[E_COUNT] = {45000, 20000, 2500, 7000, 0, 0, 3000, 100, 0};
const int64_t START_PARTS[P_COUNT] = {6, 4, 4, 3, 3, 2};  // enough for one more vehicle

const char* UNIT_NAME[U_TYPE_COUNT] = {"Harvester", "Transport", "Grader"};

// Technology tree, generated: one technology per level of each building and unit.
namespace {
struct TechRowSpec { const char* name; int kind, type; int basePts; int cross; const char* what; };
// cross: no longer used for requirements (see PARTNER); kept so the table reads as before
const TechRowSpec TROW[TECH_ROWS] = {
    {"Ore refining",       TK_BUILDING, B_PROCESSOR,  300, B_PUMP,                     "faster processing, bigger storage"},
    {"Storage systems",    TK_BUILDING, B_WAREHOUSE,  250, LEVELED_BUILDINGS + U_TRANSPORT, "bigger storage"},
    {"Pumping",            TK_BUILDING, B_PUMP,       250, B_PROCESSOR,                "more water per second"},
    {"Tank engineering",   TK_BUILDING, B_TANK,       200, B_PROCESSOR,                "bigger tanks"},
    {"Hydroponics",        TK_BUILDING, B_GREENHOUSE, 300, B_UNIVERSITY,               "more food from the same inputs"},
    {"Food preservation",  TK_BUILDING, B_FOODSTORE,  200, B_TANK,                     "bigger food storage"},
    {"Habitat design",     TK_BUILDING, B_QUARTERS,   300, B_GREENHOUSE,               "more homes, food and water storage"},
    {"Research methods",   TK_BUILDING, B_UNIVERSITY, 400, B_QUARTERS,                 "faster research"},
    {"Ice melting",        TK_BUILDING, B_BOILER,     200, B_PUMP,                     "more water per second from ice"},
    {"Excavation",         TK_UNIT,     U_HARVESTER,  300, B_PROCESSOR,                "digs faster, carries more ore, drives faster"},
    {"Logistics",          TK_UNIT,     U_TRANSPORT,  250, B_UNIVERSITY,               "carries more, drives faster"},
    {"Earthworks",         TK_UNIT,     U_GRADER,     250, LEVELED_BUILDINGS + U_HARVESTER, "grades faster, carries more fill, drives faster"},
    {"Inventory control",  TK_BUILDING, B_DEPOT,      200, B_WAREHOUSE,                "bigger parts storage"},
    {"Metalworking",       TK_BUILDING, B_FABSHOP,    250, B_PROCESSOR,                "makes frames and panels faster"},
    {"Precision machining",TK_BUILDING, B_MECHSHOP,   250, LEVELED_BUILDINGS + U_TYPE_COUNT + 1, "makes gearboxes and hydraulics faster"},
    {"Electronics",        TK_BUILDING, B_ELECSHOP,   300, B_UNIVERSITY,               "makes motors and circuit boards faster"},
    {"Vehicle assembly",   TK_BUILDING, B_ASSEMBLY,   300, LEVELED_BUILDINGS + U_TYPE_COUNT + 2, "builds vehicles faster"},
};
// A name for each technology, levels 2 to 10, row by row
const char* TTITLE[TECH_ROWS][MAX_LEVEL - 1] = {
    {"Blast furnaces", "Ball mills", "Froth flotation", "Magnetic separation", "Isotope separation", "Electrowinning", "Plasma smelting", "Molecular sieves", "Atomic sorting"},
    {"Pallet racking", "High-bay shelving", "Automated stackers", "Inflatable domes", "Pressure vaults", "Robotic retrieval", "Deep silos", "Compressed storage", "Pocket warehouses"},
    {"Centrifugal pumps", "Turbine blades", "Multistage pumps", "Intake filters", "Deep intakes", "Magnetic bearings", "Siphon arrays", "Hydraulic rams", "Lossless flow"},
    {"Sealed cells", "Welded shells", "Insulated walls", "Buried cisterns", "Pressurised tanks", "Carbon-fibre hulls", "Cryogenic tanks", "Aquifer banks", "Reservoir domes"},
    {"Grow lights", "Nutrient film", "Aeroponics", "Vertical racks", "Gene-tuned crops", "Spectral lighting", "Closed ecosystems", "Artificial photosynthesis", "Perfect harvest"},
    {"Vacuum sealing", "Cold rooms", "Freeze drying", "Controlled atmosphere", "Irradiation", "Cryo lockers", "Stasis crates", "Nutrient bricks", "Endless pantry"},
    {"Bunk modules", "Stacked pods", "Shared kitchens", "Regolith shielding", "Arcologies", "Recycled air", "Garden atria", "Spire towers", "Living cities"},
    {"Lab benches", "Peer review", "Simulation clusters", "Remote sensing", "Orbital mechanics", "Quantum computing", "AI assistants", "Plasma physics", "Unified theory"},
    {"Heating coils", "Steam lances", "Heat exchangers", "Microwave melting", "Geothermal taps", "Vacuum distillation", "Induction cores", "Plasma torches", "Instant thaw"},
    {"Hardened teeth", "Hydraulic arms", "Wide buckets", "Diamond cutters", "Bucket wheels", "Sonic drills", "Laser cutters", "Plasma bores", "Mole engines"},
    {"Route planning", "Bigger beds", "Electric drive", "Self-steering", "Convoy links", "Tandem trailers", "Hover skids", "Swarm dispatch", "Zero-wait freight"},
    {"Blade angling", "Laser levels", "Compactors", "Wide blades", "Satellite grading", "Rock rippers", "Terrain scanners", "Mass movers", "Terraforming"},
    {"Barcoding", "Bin systems", "Gantry cranes", "Kitting lines", "Smart shelving", "Drone pickers", "Dense racking", "Predictive stock", "Infinite shelf"},
    {"Arc welding", "Press brakes", "Plasma cutting", "Robotic welders", "Laser cutting", "Hydroforming", "Metal printing", "Friction stir welding", "Nano alloys"},
    {"Lathes", "Milling machines", "CNC machining", "Gear hobbing", "Heat treating", "Five-axis mills", "Superfinishing", "Micron tolerances", "Perfect fits"},
    {"Soldering", "Printed boards", "Surface mounting", "Clean rooms", "Photolithography", "Multilayer chips", "Wafer stacking", "Quantum dots", "Self-assembling circuits"},
    {"Jigs and fixtures", "Moving line", "Modular chassis", "Torque robots", "Quality gates", "Parallel lines", "Lights-out factory", "Just-in-time", "Self-building machines"},
};
// Related fields of each row, needed in turn from level 3: level 3 needs the first, 4 the
// second, 5 the third, 6 the first again... At levels 3, 6 and 9 the partner must be one level
// lower, at the other levels two lower, so the tree stays deep without becoming a grind.
// Rows: 0 ore refining, 1 storage, 2 pumping, 3 tanks, 4 hydroponics, 5 food preservation,
// 6 habitat, 7 research methods, 8 ice melting, 9 excavation, 10 logistics, 11 earthworks,
// 12 inventory, 13 metalworking, 14 precision machining, 15 electronics, 16 vehicle assembly.
const int PARTNER[TECH_ROWS][3] = {
    {9, 2, 13},   // Ore refining: excavation, pumping (flotation water), metalworking
    {10, 3, 12},  // Storage systems: logistics, tanks, inventory control
    {0, 8, 14},   // Pumping: ore refining, ice melting, precision machining
    {0, 2, 13},   // Tank engineering: ore refining, pumping, metalworking
    {2, 7, 15},   // Hydroponics: pumping, research methods, electronics
    {4, 3, 1},    // Food preservation: hydroponics, tanks, storage
    {4, 5, 15},   // Habitat design: hydroponics, food preservation, electronics
    {6, 15, 0},   // Research methods: habitat, electronics, ore refining
    {2, 3, 14},   // Ice melting: pumping, tanks, precision machining
    {0, 14, 11},  // Excavation: ore refining, precision machining, earthworks
    {1, 15, 16},  // Logistics: storage, electronics, vehicle assembly
    {9, 13, 14},  // Earthworks: excavation, metalworking, precision machining
    {1, 10, 15},  // Inventory control: storage, logistics, electronics
    {0, 14, 3},   // Metalworking: ore refining, precision machining, tanks
    {13, 15, 2},  // Precision machining: metalworking, electronics, pumping
    {7, 0, 13},   // Electronics: research methods, ore refining, metalworking
    {13, 14, 15}, // Vehicle assembly: metalworking, precision machining, electronics
};
constexpr int ROW_RESEARCH = 7;
std::vector<TechSpec> gTech;
std::vector<std::string> gTechText;  // names and effects (kept alive for the const char*)
const TechSpec* BuildTech() {
    gTech.assign(TECH_COUNT, TechSpec{});
    gTechText.assign(2 * TECH_COUNT, "");
    for (int r = 0; r < TECH_ROWS; r++) {
        const TechRowSpec& R = TROW[r];
        for (int l = 2; l <= MAX_LEVEL; l++) {
            int t = TechIndex(r, l);
            TechSpec& T = gTech[t];
            gTechText[2 * t] = std::string(TTITLE[r][l - 2]) + " (" + R.name + " " + std::to_string(l) + ")";
            char buf[160];
            float m = LevelMul(l);
            if (R.kind == TK_BUILDING && R.type == B_GREENHOUSE) snprintf(buf, sizeof buf, "Level %d: %d food per cycle (same inputs)", l, GROW_FOOD + 12 * (l - 1));
            else if (R.kind == TK_BUILDING && R.type == B_QUARTERS) snprintf(buf, sizeof buf, "Level %d: homes for %d, x%.2f food and water storage", l, (int)(QUARTERS_CAP * m + 0.5f), m);
            else snprintf(buf, sizeof buf, "Level %d: x%.2f (%s)", l, m, R.what);
            gTechText[2 * t + 1] = buf;
            T.name = gTechText[2 * t].c_str();
            T.effect = gTechText[2 * t + 1].c_str();
            T.kind = R.kind; T.type = R.type; T.level = l;
            T.title = TTITLE[r][l - 2]; T.field = R.name;
            T.cost = (int)std::lround(R.basePts * (0.5 + 0.25 * (l - 1)) / 10.0) * 10;  // 2: 0.75x .. 10: 2.75x
            T.pre[0] = l > 2 ? TechIndex(r, l - 1) : -1;
            T.pre[1] = T.pre[2] = -1;
            if (l >= 3) {
                int pl = (l % 3 == 0) ? l - 1 : std::max(2, l - 2);
                int late = r >= LEVELED_BUILDINGS + U_TYPE_COUNT ? 1 : 0;  // production rows used their first partner at level 2
                T.pre[1] = TechIndex(PARTNER[r][(l - 3 + late) % 3], pl);
            } else if (r >= LEVELED_BUILDINGS + U_TYPE_COUNT) {
                T.pre[1] = TechIndex(PARTNER[r][0], 2);   // production rows start from a related field
            }
            if (r != ROW_RESEARCH && (l == 5 || l == 8 || l == 10)) T.pre[2] = TechIndex(ROW_RESEARCH, l - 2);
            // materials: the mix of what is being researched, RESEARCH_MAT_PER_POINT per point in total
            // (no base metals: labs use advanced metals, rare earths and the rest of the mix)
            Cost bc = LevelCost(R.kind == TK_BUILDING ? BUILDING_COST[R.type] : UNIT_COST[R.type], l);
            bc.m[E_BASE_METAL] = 0;
            int64_t tot = 0;
            for (int e = 0; e < E_COUNT; e++) tot += bc.m[e];
            for (int e = 0; e < E_COUNT; e++)
                T.mat.m[e] = tot > 0 ? (int64_t)std::lround((double)bc.m[e] * T.cost * RESEARCH_MAT_PER_POINT / tot / 10.0) * 10 : 0;
        }
    }
    return gTech.data();
}
}  // namespace

const char* JOB_NAME[JOB_COUNT] = {"Materials", "Organics", "Food", "Quarters", "Balance", "Parts"};
const char* STATE_NAME[] = {"Idle", "Going to dig", "Digging", "Going to unload", "Unloading",
                            "Going to pick up", "Loading", "Delivering", "Unloading", "Waiting",
                            "Going to grade", "Grading"};

int HexDist(int x0, int y0, int x1, int y1) {
    int q0 = x0 - (y0 - (y0 & 1)) / 2, q1 = x1 - (y1 - (y1 & 1)) / 2;
    int dq = q1 - q0, dr = y1 - y0;
    return (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
}

// What each building needs from the tech tree before it can be built
int UnlockTech(int t) {
    switch (t) {
        case B_BATTERY: return TechIndex(B_TANK, 2);          // Tank engineering 2: storage
        case B_COMBUSTION: return TechIndex(B_PROCESSOR, 2);  // Ore refining 2: furnaces
        case B_WIND: return TechIndex(B_PUMP, 3);             // Pumping 3: turbines
        case B_FISSION: return TechIndex(B_PROCESSOR, 6);     // Ore refining 6: fuel rods
        case B_FUSION: return TechIndex(B_UNIVERSITY, 9);     // Research methods 9
        case B_LAUNCHER: case B_CONVERTER: return TechIndex(B_UNIVERSITY, 6);  // Research methods 6
        default: return -1;
    }
}
static bool StoreType(int t) { return t == B_WAREHOUSE || t == B_GREENHOUSE || t == B_FOODSTORE || t == B_DEPOT; }  // types that link into groups
bool Game::Unlocked(int type) const { int t = UnlockTech(type); return t < 0 || Researched(t); }

float Game::Sun() const {  // a day starts at dawn when the colony lands
    return std::max(0.0f, std::sin(2 * 3.14159265f * (float)std::fmod(time, (double)DAY_LENGTH) / DAY_LENGTH));
}
float Game::Wind() const {
    float t = (float)time;
    float w = 0.5f + 0.3f * std::sin(t / 97.0f + map->seed % 7) + 0.2f * std::sin(t / 41.0f + 1.3f) + 0.12f * std::sin(t / 13.0f + 0.7f);
    return std::clamp(w, 0.05f, 1.0f);
}
float Game::PlantOutput(const Building& b) const {
    switch (b.type) {
        case B_SOLAR: {  // weaker under an atmosphere and toward the poles
            float lat = H() > 1 ? std::fabs((float)b.y / (H() - 1) * 2 - 1) : 0;
            float air = map->body == BODY_PLANET ? 0.75f : 1.0f;
            return SOLAR_PEAK * Sun() * air * (1 - 0.5f * lat);
        }
        case B_WIND: {  // planets only; more wind higher up
            if (map->body != BODY_PLANET) return 0;
            float hn = map->maxH > map->minH ? (float)(b.groundLevel - map->minH) / (map->maxH - map->minH) : 0.5f;
            return WIND_PEAK * Wind() * (0.6f + 0.8f * std::clamp(hn, 0.0f, 1.0f));
        }
        case B_COMBUSTION: return COMBUSTION_POWER;
        case B_FISSION: return FISSION_POWER;
        case B_FUSION: return FUSION_POWER;
        default: return 0;
    }
}

// Supply: the lander and free plants (sun, wind) first, then fuel-burning plants only as much
// as needed, then the batteries. A surplus from free plants charges the batteries.
// Buildings get power in the same order as workers; the rest stop.
void Game::UpdatePower(float dt) {
    std::vector<int> order;
    static const int ORDER[] = {B_QUARTERS, B_PUMP, B_BOILER, B_INTAKE, B_ICEDRILL, B_TANK, B_GREENHOUSE, B_FOODSTORE,
                                B_PROCESSOR, B_WAREHOUSE, B_DEPOT, B_ASSEMBLY, B_FABSHOP, B_MECHSHOP, B_ELECSHOP,
                                B_UNIVERSITY, B_CONVERTER, B_LAUNCHER};
    float demand = 0;
    for (int t : ORDER)
        for (size_t i = 0; i < buildings.size(); i++)
            if (buildings[i].alive && buildings[i].type == t && buildings[i].crew && buildings[i].powerOn) { order.push_back((int)i); demand += buildings[i].PowerUse(); }
    float freeP = LANDER_POWER, fuelP = 0, store = 0, room = 0;
    for (Building& b : buildings) {
        if (!b.alive) continue;
        if (b.type == B_BATTERY) { store += b.charge; room += BATTERY_CAP - b.charge; continue; }
        if (!IsPlant(b.type)) continue;
        b.output = 0;
        if (!b.crew) { b.why = b.staffOn ? "No workers" : "Staffing switched off"; continue; }
        if (!b.powerOn) { b.why = "Switched off from the grid"; continue; }
        float o = PlantOutput(b);
        b.why.clear();
        if (b.type == B_COMBUSTION && Stock(E_BASIC_ORG) <= 0) { b.why = "No fuel: needs basic organics"; o = 0; }
        if (b.type == B_FISSION && Stock(E_RADIOACTIVE) <= 0) { b.why = "No fuel: needs radioactives"; o = 0; }
        if ((b.type == B_FISSION || b.type == B_FUSION) && b.water <= 0) { b.why = b.target < 0 ? "No water: needs a pipeline to water tanks" : "No water: the tanks are empty"; o = 0; }
        if (b.type == B_SOLAR && o <= 0) b.why = "Night";
        if (b.type == B_WIND && map->body != BODY_PLANET) b.why = "No wind: only planets have air";
        b.output = o;
        if (b.type == B_SOLAR || b.type == B_WIND) freeP += o; else fuelP += o;
    }
    float fuelUse = std::clamp(demand - freeP, 0.0f, fuelP);
    float load = fuelP > 0 ? fuelUse / fuelP : 0;
    float rate = 0;  // battery limit: BATTERY_RATE per battery
    for (const Building& b : buildings) if (b.alive && b.type == B_BATTERY) rate += BATTERY_RATE;
    float need = demand - freeP - fuelUse;
    float discharge = need > 0 ? std::min({need, rate, dt > 0 ? store / dt : 0.0f}) : 0;
    float avail = freeP + fuelUse + discharge;
    // hand out the power
    float used = 0;
    for (Building& b : buildings) if (b.alive && !IsPlant(b.type) && b.type != B_BATTERY && POWER_USE[b.type] > 0) b.powered = false;
    for (int i : order) {
        Building& b = buildings[i];
        if (used + b.PowerUse() <= avail + 1e-3f) { b.powered = true; used += b.PowerUse(); }
    }
    for (Building& b : buildings) if (b.alive && (IsPlant(b.type) || b.type == B_BATTERY || POWER_USE[b.type] <= 0)) b.powered = true;
    // fuel actually burnt, and the batteries
    float fromFuel = std::clamp(used - freeP, 0.0f, fuelUse);
    load = fuelP > 0 ? fromFuel / fuelP : 0;
    float fromBattery = std::max(0.0f, used - freeP - fromFuel);
    float surplus = std::max(0.0f, freeP - used);
    batteryFlow = fromBattery > 0 ? -fromBattery : std::min({surplus, rate, dt > 0 ? room / dt : 0.0f});
    if (batteryFlow != 0) {  // share it out evenly
        int nb = 0;
        for (const Building& b : buildings) if (b.alive && b.type == B_BATTERY) nb++;
        for (Building& b : buildings)
            if (b.alive && b.type == B_BATTERY) b.charge = std::clamp(b.charge + batteryFlow * dt / nb, 0.0f, BATTERY_CAP);
    }
    for (Building& b : buildings) {
        if (!b.alive || b.output <= 0 || (b.type != B_COMBUSTION && b.type != B_FISSION && b.type != B_FUSION)) continue;
        b.output *= load;  // throttled to what is needed
        float f = load * dt;  // share of full-load seconds
        if (b.type == B_COMBUSTION) { b.fuelAcc += f * COMBUSTION_FUEL; }
        if (b.type == B_FISSION) { b.fuelAcc += f * FISSION_FUEL; b.accum2 += f * FISSION_WATER; }
        if (b.type == B_FUSION) b.accum2 += f * FUSION_WATER;
        while (b.fuelAcc >= 1) {
            b.fuelAcc -= 1;
            Cost c{};
            c.m[b.type == B_COMBUSTION ? E_BASIC_ORG : E_RADIOACTIVE] = 1;
            if (Afford(c).empty()) Pay(c);
        }
        while (b.accum2 >= 1 && b.water > 0) { b.accum2 -= 1; b.water--; }
    }
    powerSupply = freeP + fuelP + std::min(rate, dt > 0 ? store / dt : 0.0f);
    powerDemand = demand;
    powerUsed = used;
    for (Building& b : buildings) if (b.alive) b.staffed = b.crew && b.powered;
}

void Game::AddVP(double v, const std::string& why) {
    if (v <= 0) return;
    vp += v;
    events.push_back(why);
    if (!won && vp >= vpTarget) {
        won = true;
        events.push_back("VICTORY! The colony reached " + std::to_string(vpTarget) + " victory points. You can keep playing.");
    }
}
std::string Game::SetConvert(int b, int from, int to) {
    if (b < 0 || b >= (int)buildings.size() || buildings[b].type != B_CONVERTER) return "Not a converter";
    if (from == to && from >= 0) return "Choose two different materials";
    buildings[b].sel1 = from; buildings[b].sel2 = to; buildings[b].progress = 0;
    return "";
}
// A rocket is prepared (power, workers, water as propellant) then flies off with a payload
// The payload is LAUNCH_PAYLOAD units of a material, or LAUNCH_PARTS machine parts of one kind
// (sel1 = E_COUNT + part); parts are worth far more points than their materials.
void Game::UpdateLauncher(Building& b, float dt) {
    if (!b.staffed) { b.why = StopReason(b); return; }
    auto have = [&](int k) { return k < E_COUNT ? Stock(k) >= LAUNCH_PAYLOAD : PartStock(k - E_COUNT) >= LAUNCH_PARTS; };
    auto worth = [&](int k) { return k < E_COUNT ? LAUNCH_PAYLOAD / 1000.0 * VP_PER_1000[k] : (double)LAUNCH_PARTS * PART_VP[k - E_COUNT]; };
    int e = b.sel1;
    if (e < 0) {  // auto: the load worth the most points that the colony has in full
        double best = -1;
        for (int k = 0; k < E_COUNT + P_COUNT; k++) if (have(k) && worth(k) > best) { best = worth(k); e = k; }
    }
    if (e < 0 || !have(e)) {
        b.why = e >= E_COUNT ? "Waiting for a full payload (" + std::to_string(LAUNCH_PARTS) + " " + PART_NAME[e - E_COUNT] + ")"
              : e >= 0 ? "Waiting for a full payload (" + std::to_string(LAUNCH_PAYLOAD) + " " + ELEM_NAME[e] + ")"
              : "Waiting for a full payload (" + std::to_string(LAUNCH_PAYLOAD) + " units of a material or " + std::to_string(LAUNCH_PARTS) + " parts of a kind)";
        return;
    }
    if (b.water < LAUNCH_WATER && b.progress >= 0.99f) { b.why = "Waiting for propellant (water by pipeline)"; return; }
    b.why.clear();
    b.progress = std::min(1.0f, b.progress + dt / LAUNCH_TIME);
    if (b.progress < 1 || b.water < LAUNCH_WATER) return;
    Cost c{};
    if (e < E_COUNT) c.m[e] = LAUNCH_PAYLOAD; else c.p[e - E_COUNT] = LAUNCH_PARTS;
    Pay(c);
    b.water -= LAUNCH_WATER;
    b.progress = 0;
    double v = worth(e);
    char buf[160];
    if (e < E_COUNT) {
        exported[e] += LAUNCH_PAYLOAD;
        snprintf(buf, sizeof buf, "Rocket launched: %d %s exported, +%.0f victory points.", LAUNCH_PAYLOAD, ELEM_NAME[e], v);
    } else {
        exportedParts[e - E_COUNT] += LAUNCH_PARTS;
        snprintf(buf, sizeof buf, "Rocket launched: %d %s exported, +%.0f victory points.", LAUNCH_PARTS, PART_NAME[e - E_COUNT], v);
    }
    AddVP(v, buf);
}

// ------------------------------------------------------------ production chain
// A machine shop takes the materials of one part from the colony stock, makes it, and keeps
// the finished parts until a transport takes them to a parts depot.
std::string Game::SetShopPart(int bi, int part) {
    if (bi < 0 || bi >= (int)buildings.size() || !IsShop(buildings[bi].type)) return "Not a machine shop";
    Building& b = buildings[bi];
    if (part >= 0 && ShopOf(part) != b.type) return "This shop does not make that part";
    b.sel1 = part;
    return "";
}
void Game::UpdateShop(Building& b, float dt) {
    if (!b.staffed) { b.why = StopReason(b); return; }
    if (!b.prodOn) { b.why = b.job >= 0 ? "Production stopped (the part in progress waits)" : "Production stopped"; return; }
    if (b.job < 0) {
        if (b.PartsTotal() >= SHOP_PART_CAP) { b.why = "Full: waiting for a transport to a parts depot"; return; }
        int cand[2], n = 0;
        if (b.sel1 >= 0 && ShopOf(b.sel1) == b.type) cand[n++] = b.sel1;
        else {  // auto: the part the colony has fewer of first
            int a0 = ShopPart(b.type, 0), a1 = ShopPart(b.type, 1);
            int64_t s0 = PartStock(a0), s1 = PartStock(a1);  // (counts the parts waiting in shops)
            cand[n++] = s1 < s0 ? a1 : a0; cand[n++] = s1 < s0 ? a0 : a1;
        }
        std::string miss;
        for (int k = 0; k < n && b.job < 0; k++) {
            std::string w = Afford(PART_RECIPE[cand[k]]);
            if (w.empty()) { Pay(PART_RECIPE[cand[k]]); b.job = cand[k]; b.progress = 0; }
            else if (miss.empty()) miss = w;
        }
        if (b.job < 0) { b.why = "Waiting for materials (" + miss.substr(miss.rfind("Missing ", 0) == 0 ? 8 : 0) + ")"; return; }
    }
    b.why.clear();
    b.progress += dt * b.Mul() / PART_TIME[b.job];
    if (b.progress < 1) return;
    b.parts[b.job]++;
    b.job = -1;
    b.progress = 0;
}
// Assembly plant: vehicles are made one at a time, in the order they were asked for. The
// materials and parts are taken when one is started; a finished vehicle drives out onto a
// free tile next to the plant (a transport onto a road).
std::string Game::OrderUnit(int bi, int type, int level) {
    if (type < 0 || type >= U_TYPE_COUNT) return "Unknown vehicle";
    if (setup) return "Finish the landing first";
    if (level < 1 || level > MaxLevel(TK_UNIT, type)) return "Level " + std::to_string(level) + " is not researched yet";
    if (bi < 0) {  // the least busy plant (staffed ones first)
        int64_t best = INT64_MAX;
        for (size_t i = 0; i < buildings.size(); i++) {
            const Building& b = buildings[i];
            if (!b.alive || b.type != B_ASSEMBLY) continue;
            int64_t load = (int64_t)b.orders.size() * 2 + (b.job >= 0) + (b.staffed ? 0 : 100);
            if (load < best) { best = load; bi = (int)i; }
        }
        if (bi < 0) return "Vehicles are made by assembly plants: build one first (Industry tab)";
    }
    Building& b = buildings[bi];
    if (!b.alive || b.type != B_ASSEMBLY) return "Not an assembly plant";
    if ((int)b.orders.size() >= ASSEMBLY_QUEUE) return "Its order list is full";
    b.orders.push_back(type + 16 * level);
    return "";
}
void Game::CancelOrder(int bi, int k) {
    if (bi < 0 || bi >= (int)buildings.size() || buildings[bi].type != B_ASSEMBLY) return;
    Building& b = buildings[bi];
    if (k < 0) {
        if (b.job >= 0) Refund(BuildCost(TK_UNIT, b.job % 16, b.job / 16), 100);  // nothing was built yet: all back
        b.job = -1; b.progress = 0;
    } else if (k < (int)b.orders.size()) b.orders.erase(b.orders.begin() + k);
}
bool Game::SpawnTile(int bi, int type, int& ox, int& oy) const {
    const Building& b = buildings[bi];
    std::vector<int> fp;
    Footprint(b.type, b.x, b.y, fp, b.rot);
    int fallback = -1;
    for (int t : fp) {
        int n[6][2];
        Neighbours(t % W(), t / W(), n);
        for (auto& p : n) {
            if (!In(p[0], p[1]) || !Walkable(type, p[0], p[1]) || UnitAt(p[0], p[1]) >= 0) continue;
            int i = Idx(p[0], p[1]);
            if (BlockerAt(i, -1) >= 0) continue;
            if (road[i]) { ox = p[0]; oy = p[1]; return true; }  // a road first
            if (fallback < 0) fallback = i;
        }
    }
    if (fallback < 0) return false;
    ox = fallback % W(); oy = fallback / W();
    return true;
}
void Game::UpdateAssembly(Building& b, float dt) {
    if (b.job < 0 && b.orders.empty()) { b.why = "Idle: order a vehicle in its panel"; b.progress = 0; return; }
    if (!b.staffed) { b.why = StopReason(b); return; }
    if (b.job < 0) {
        int o = b.orders.front(), type = o % 16, level = o / 16;
        Cost c = BuildCost(TK_UNIT, type, level);
        std::string miss = Afford(c);
        if (!miss.empty()) { b.why = std::string(UNIT_NAME[type]) + ": waiting for " + miss.substr(miss.rfind("Missing ", 0) == 0 ? 8 : 0); return; }
        Pay(c);
        b.job = o;
        b.progress = 0;
        b.orders.erase(b.orders.begin());
    }
    int type = b.job % 16, level = b.job / 16;
    b.progress = std::min(1.0f, b.progress + dt * b.Mul() / AssemblyTime(type, level));
    if (b.progress < 1) { b.why.clear(); return; }
    int x, y;
    if (!SpawnTile((int)(&b - &buildings[0]), type, x, y)) {
        b.why = type == U_TRANSPORT ? "Transport ready: needs a free road tile next to the plant" : std::string(UNIT_NAME[type]) + " ready: needs a free tile next to the plant";
        return;
    }
    b.why.clear();
    SpawnUnit(type, x, y, level);
    b.job = -1;
    b.progress = 0;
    events.push_back(std::string("Assembly plant: a new ") + UNIT_NAME[type] + (level > 1 ? " (level " + std::to_string(level) + ")" : "") + " rolled out.");
}
void Game::UpdateConverter(Building& b, float dt) {
    if (b.sel1 < 0 || b.sel2 < 0) { b.why = "Choose what to convert"; return; }
    if (!b.staffed) { b.why = StopReason(b); return; }
    if (Stock(b.sel1) < CONVERT_BATCH) { b.why = std::string("Waiting for ") + ELEM_NAME[b.sel1]; return; }
    b.why.clear();
    b.progress += dt / CONVERT_TIME;
    if (b.progress < 1) return;
    b.progress = 0;
    Cost in{}, out{};
    in.m[b.sel1] = CONVERT_BATCH;
    out.m[b.sel2] = (int64_t)(CONVERT_BATCH * VP_PER_1000[b.sel1] / VP_PER_1000[b.sel2] * CONVERT_EFFICIENCY);
    Pay(in);
    Refund(out, 100);
}

void Game::Init(Map* m) {
    map = m;
    grpRev = 0xffffffffu; grpN = 0;
    road.assign((size_t)m->W * m->H, 0);
    pipe.assign((size_t)m->W * m->H, 0);
    events.clear();
    netDirty = true;
    occ.assign((size_t)m->W * m->H, -1);
    siteMask.assign((size_t)m->W * m->H, 0);
    sites.clear();
    buildings.clear();
    units.clear();
    time = 0;
    for (int e = 0; e < E_COUNT; e++) { trashed[e] = 0; supplies[e] = START_SUPPLIES[e]; }
    for (int p = 0; p < P_COUNT; p++) { supplyParts[p] = START_PARTS[p]; exportedParts[p] = 0; }
    kitStep = 0; kitPlaced.clear();
    difficulty = 1; setup = false; homeless = 0; birthT = homelessT = 0; deaths = births = 0;
    research = -1;
    vp = 0; vpTarget = 250; won = false; popHundreds = 0;
    for (double& x : exported) x = 0;
    powerSupply = powerDemand = powerUsed = batteryFlow = 0;
    for (int t = 0; t < TECH_COUNT; t++) { researched[t] = 0; techPoints[t] = 0; }
    for (double& o : matOwed) o = 0;
    researchWait.clear();
}

// ---------------------------------------------------------------- research
std::string Game::CanResearch(int t) const {
    if (t < 0 || t >= TECH_COUNT) return "Unknown technology";
    if (Researched(t)) return "Already researched";
    std::string miss;
    for (int p : TECH[t].pre)
        if (p >= 0 && !Researched(p)) miss += (miss.empty() ? "" : " and ") + std::string(TECH[p].name);
    return miss.empty() ? "" : "Needs " + miss + " first";
}
void Game::SetResearch(int t) {
    if (t < 0) { research = -1; return; }
    if (CanResearch(t).empty()) research = t;
}
float Game::ResearchRate() const {
    float r = 0;
    for (const Building& b : buildings)
        if (b.alive && b.type == B_UNIVERSITY && b.staffed && b.target >= 0) r += b.ResearchRate();
    return r;
}
int Game::TechFor(int kind, int type, int level) const {
    for (int t = 0; t < TECH_COUNT; t++)
        if (TECH[t].kind == kind && TECH[t].type == (kind == TK_BUILDING ? TechType(type) : type) && TECH[t].level == level) return t;
    return -1;
}
int Game::MaxLevel(int kind, int type) const {
    int l = 1;
    while (l < MAX_LEVEL) {
        int t = TechFor(kind, type, l + 1);
        if (t < 0 || !Researched(t)) break;
        l++;
    }
    return l;
}
Cost LevelCost(const Cost& base, int level) {
    if (level <= 1) return base;
    double t = (level - 1) / (double)(MAX_LEVEL - 1);  // 0 at level 1 .. 1 at level 10
    Cost c = base;
    c.m[E_BASE_METAL] = (int64_t)(base.m[E_BASE_METAL] * (1 + 0.25 * t));
    c.m[E_ADV_METAL] = (int64_t)(base.m[E_ADV_METAL] * (1 + 1.8 * t));
    c.m[E_RARE_EARTH] = (int64_t)std::max(base.m[E_RARE_EARTH] * (1 + 3.5 * t), base.m[E_BASE_METAL] * 0.11 * t);
    c.m[E_BASIC_ORG] = (int64_t)(base.m[E_BASIC_ORG] * (1 + 0.7 * t));
    c.m[E_COMPLEX_ORG] = (int64_t)(base.m[E_COMPLEX_ORG] * (1 + 0.7 * t));
    c.m[E_NITRATE] = base.m[E_NITRATE] + (level >= 4 ? (int64_t)(base.m[E_BASE_METAL] * 0.06 * t) : 0);
    c.m[E_SILICON] = (int64_t)(base.m[E_SILICON] * (1 + 1.0 * t));
    c.m[E_PRECIOUS] = (int64_t)(base.m[E_PRECIOUS] * (1 + 1.5 * t));
    c.m[E_RADIOACTIVE] = (int64_t)(base.m[E_RADIOACTIVE] * (1 + 0.7 * t));
    for (int e = 0; e < E_COUNT; e++) c.m[e] = (c.m[e] + 5) / 10 * 10;  // round to 10
    for (int p = 0; p < P_COUNT; p++) c.p[p] = 0;
    return c;
}
// Machine parts needed to bring one building or unit from toLevel - 1 to toLevel
static void AddUpgradeParts(Cost& c, int kind, int type, int toLevel) {
    if (toLevel < 2) return;
    double f = 1 + 0.25 * (toLevel - 2);  // level 2: x1 .. level 10: x3
    for (int p = 0; p < P_COUNT; p++) {
        double base = kind == TK_BUILDING ? (HasLevels(type) ? UPGRADE_PARTS[type].p[p] : 0) : UNIT_COST[type].p[p] * 0.5;
        if (base > 0) c.p[p] += std::max<int64_t>(1, std::lround(base * f));
    }
}
// A new one at a level: the level's materials, its own parts (vehicles, complex buildings),
// and for a building above level 1 the parts of every upgrade up to that level.
Cost Game::BuildCost(int kind, int type, int level) const {
    const Cost& base = kind == TK_BUILDING ? BUILDING_COST[type] : UNIT_COST[type];
    Cost c = LevelCost(base, level);
    for (int p = 0; p < P_COUNT; p++)
        c.p[p] = kind == TK_UNIT ? (int64_t)std::lround(base.p[p] * (1 + 0.15 * (level - 1))) : base.p[p];
    if (kind == TK_BUILDING) for (int l = 2; l <= level; l++) AddUpgradeParts(c, kind, type, l);
    return c;
}
// Refitting: the difference between the two levels plus 10% of the new level's cost for the work.
// The frame stays, so a refit takes little base metal (8% of the new level's) but a lot of
// advanced metal: the new parts are worth 20% of the new level's base metal, in advanced metal.
Cost Game::UpgradeCost(int kind, int type, int toLevel) const {
    Cost next = BuildCost(kind, type, toLevel), cur = BuildCost(kind, type, toLevel - 1), c;
    for (int e = 0; e < E_COUNT; e++) c.m[e] = std::max<int64_t>(0, next.m[e] - cur.m[e]) + (next.m[e] / 10 + 5) / 10 * 10;
    c.m[E_BASE_METAL] = (next.m[E_BASE_METAL] * 8 / 100 + 5) / 10 * 10;
    c.m[E_ADV_METAL] += (next.m[E_BASE_METAL] * 20 / 100 + 5) / 10 * 10;
    for (int p = 0; p < P_COUNT; p++) c.p[p] = 0;
    AddUpgradeParts(c, kind, type, toLevel);  // the new machinery
    return c;
}
std::string Game::CanUpgrade(int kind, int id) const {
    int type, level;
    if (kind == TK_BUILDING) {
        if (id < 0 || id >= (int)buildings.size() || !buildings[id].alive) return "Nothing to upgrade";
        type = buildings[id].type; level = buildings[id].level;
    } else {
        if (id < 0 || id >= (int)units.size() || !units[id].alive) return "Nothing to upgrade";
        type = units[id].type; level = units[id].level;
    }
    if (setup) return "Finish the landing first";
    if (kind == TK_BUILDING && buildings[id].upgrading) return "Already being upgraded";
    if (level >= MAX_LEVEL) return "Already at the top level";
    if (kind == TK_BUILDING && TechRow(kind, type) < 0) return "This building has one level";
    if (MaxLevel(kind, type) <= level) {
        int t = TechFor(kind, type, level + 1);
        return std::string("Research ") + (t >= 0 ? TECH[t].name : "?") + " to reach level " + std::to_string(level + 1);
    }
    return Afford(UpgradeCost(kind, type, level + 1));
}
bool Game::Upgrade(int kind, int id) {
    if (!CanUpgrade(kind, id).empty()) return false;
    int& level = kind == TK_BUILDING ? buildings[id].level : units[id].level;
    int type = kind == TK_BUILDING ? buildings[id].type : units[id].type;
    Pay(UpgradeCost(kind, type, level + 1));
    if (kind == TK_BUILDING) {  // a crew refits it; it works at its old level until then
        Site st;
        st.kind = SITE_UPGRADE; st.type = type; st.bld = id; st.level = level + 1;
        st.x = buildings[id].x; st.y = buildings[id].y; st.rot = buildings[id].rot;
        st.total = st.left = BuildTime(type, level + 1) * UPGRADE_TIME_SHARE;
        sites.push_back(st);
        buildings[id].upgrading = true;
        return true;
    }
    level++;
    netDirty = true;
    return true;
}
int Game::UpgradeAll(int kind, int type) {
    int n = 0;
    for (bool again = true; again;) {  // lowest levels first, one level at a time
        again = false;
        for (int l = 1; l < MAX_LEVEL && !again; l++) {
            int cnt = kind == TK_BUILDING ? (int)buildings.size() : (int)units.size();
            for (int i = 0; i < cnt; i++) {
                bool match = kind == TK_BUILDING ? buildings[i].alive && TechType(buildings[i].type) == TechType(type) && buildings[i].level == l
                                                 : units[i].alive && units[i].type == type && units[i].level == l;
                if (match && Upgrade(kind, i)) { n++; again = true; }
            }
        }
    }
    return n;
}
const char* Game::UniversityStatus(int ui) const {
    const Building& b = buildings[ui];
    if (!b.staffed) return !b.staffOn && !b.crew ? "Staffing switched off: research stopped" : !b.crew ? "No workers: research stopped"
                         : !b.powerOn ? "Switched off from the grid: research stopped" : "No power: research stopped";
    if (b.target < 0) return "Not connected to living quarters: build a road between them";
    if (research < 0) return "Idle: choose a technology to research (K)";
    if (!researchWait.empty()) return researchWait.c_str();
    return "";
}

// ------------------------------------------------------------------ people
int Game::Population() const {
    int p = homeless;
    for (const Building& b : buildings) if (b.alive && b.type == B_QUARTERS) p += b.residents;
    return p;
}
int Game::Housing() const {
    int h = 0;
    for (const Building& b : buildings) if (b.alive && b.type == B_QUARTERS) h += b.Homes();
    return h;
}
int Game::WorkersNeeded() const {
    int n = 0;
    for (const Building& b : buildings) if (b.alive && (b.staffOn || b.crew)) n += BSPEC[b.type].staff;
    for (const Unit& u : units) if (u.alive) n += UNIT_STAFF[u.type];
    return n;
}
int Game::Employed() const {
    int n = 0;
    for (const Building& b : buildings) if (b.alive && b.crew) n += BSPEC[b.type].staff;
    for (const Unit& u : units) if (u.alive && u.staffed) n += UNIT_STAFF[u.type];
    return n;
}
// Hand out the people in a fixed order: survival first (homes, water, food),
// then transports, harvesters and the rest. Whatever has no workers stops.
void Game::AssignWorkers() {
    int avail = Population();
    auto give = [&](bool& staffed, int need) { staffed = avail >= need; if (staffed) avail -= need; };
    // staffing switched off: the workers stay until the task in hand is done, then leave
    auto giveB = [&](Building& b) { if (b.staffOn || (b.crew && Busy(b))) give(b.crew, BSPEC[b.type].staff); else b.crew = false; };
    static const int ORDER[] = {B_QUARTERS, B_COMBUSTION, B_FISSION, B_FUSION, B_SOLAR, B_WIND, B_BATTERY,
                                B_PUMP, B_BOILER, B_INTAKE, B_ICEDRILL, B_TANK, B_GREENHOUSE, B_FOODSTORE};
    for (int t : ORDER)
        for (Building& b : buildings) if (b.alive && b.type == t) giveB(b);
    for (int t : {U_TRANSPORT, U_HARVESTER, U_GRADER})
        for (Unit& u : units) if (u.alive && u.type == t) give(u.staffed, UNIT_STAFF[t]);
    for (int t : {B_PROCESSOR, B_WAREHOUSE, B_DEPOT, B_ASSEMBLY, B_FABSHOP, B_MECHSHOP, B_ELECSHOP, B_UNIVERSITY, B_CONVERTER, B_LAUNCHER})
        for (Building& b : buildings) if (b.alive && b.type == t) giveB(b);
    for (Building& b : buildings) if (b.alive) b.staffed = b.crew && b.powered;  // power from the last update
}
// A task the workers finish before they leave when staffing is switched off: a part, a
// vehicle, an ore unit or a conversion batch already started (and able to go on).
bool Game::Busy(const Building& b) const {
    if (!b.powered || !b.powerOn) return false;
    if (IsShop(b.type)) return b.job >= 0 && b.prodOn;
    if (b.type == B_ASSEMBLY) return b.job >= 0;
    if (b.type == B_PROCESSOR) return b.progress > 0 && !b.queue.empty();
    if (b.type == B_CONVERTER) return b.progress > 0;
    return false;
}
const char* Game::StopReason(const Building& b) const {
    if (!b.crew) return b.staffOn ? "No workers" : "Staffing switched off";
    if (!b.powerOn && POWER_USE[b.type] > 0 && !IsPlant(b.type)) return "Switched off from the grid";
    if (!b.powered) return "No power";
    return "";
}
void Game::StartColony(int diff, int target) {
    difficulty = std::clamp(diff, 0, 2);
    vpTarget = std::max(10, target);
    for (int e = 0; e < E_COUNT; e++) supplies[e] = START_SUPPLIES[e] * DIFFICULTY[difficulty].supplyPercent / 100;
    for (int p = 0; p < P_COUNT; p++) supplyParts[p] = START_PARTS[p] * DIFFICULTY[difficulty].supplyPercent / 100;
    setup = true;
    kitStep = 0;
    kitPlaced.clear();
}
// The starting kit, placed one item at a time before time starts: free, and finished at once.
// A transport gets a free road tile under it (it can only stand on a road).
std::string Game::CanPlaceKit(int x, int y, int rot) const {
    if (!setup || kitStep >= KitCount()) return "Everything is placed: land the colony";
    const KitItem& k = KIT[kitStep];
    if (k.kind == TK_BUILDING) return GroundCheck(k.type, x, y, rot, true);
    if (!In(x, y)) return "Outside the map";
    int i = Idx(x, y);
    if (occ[i] >= 0) return "A building is there";
    if (TopMat(x, y) == M_WATER || Level(x, y) <= 0) return "Can't place a vehicle on water";
    if (pipe[i]) return "A pipeline is there";
    if (UnitAt(x, y) >= 0) return "Another vehicle is there";
    return "";
}
std::string Game::PlaceKit(int x, int y, int rot) {
    std::string why = CanPlaceKit(x, y, rot);
    if (!why.empty()) return why;
    const KitItem& k = KIT[kitStep];
    KitPlaced rec{k.kind, -1, -1};
    if (k.kind == TK_BUILDING) {
        rec.id = AddBuilding(k.type, x, y, rot, 1);
        if (k.type == B_QUARTERS) {  // the colonists and their first food and water
            const DifficultySpec& d = DIFFICULTY[difficulty];
            Building& q = buildings[rec.id];
            q.residents = d.people;
            q.food = std::min<int64_t>(q.FoodCap(), (int64_t)(d.people * EAT_RATE * d.minutes * 60));
            q.water = std::min<int64_t>(q.WaterCap(), (int64_t)(d.people * DRINK_RATE * d.minutes * 60));
        }
    } else {
        if (k.type == U_TRANSPORT && !road[Idx(x, y)]) { road[Idx(x, y)] = 1; rec.road = Idx(x, y); netDirty = true; }
        rec.id = SpawnUnit(k.type, x, y, 1);
    }
    kitPlaced.push_back(rec);
    kitStep++;
    AssignWorkers();
    return "";
}
void Game::UndoKit() {
    if (!setup || kitPlaced.empty()) return;
    KitPlaced r = kitPlaced.back();
    kitPlaced.pop_back();
    kitStep = std::max(0, kitStep - 1);
    if (r.kind == TK_BUILDING) {
        if (r.id >= 0 && r.id < (int)buildings.size() && buildings[r.id].alive) {
            buildings[r.id].residents = 0;
            DestroyBuilding(r.id, false);
        }
    } else {
        if (r.id >= 0 && r.id < (int)units.size()) units[r.id].alive = false;
        if (r.road >= 0) { road[r.road] = 0; netDirty = true; }
    }
    AssignWorkers();
}
void Game::Land() {
    if (!setup || kitStep < KitCount()) return;
    setup = false;
    kitPlaced.clear();
    AssignWorkers();
    const DifficultySpec& d = DIFFICULTY[difficulty];
    events.push_back(std::string("The colony has landed: ") + std::to_string(d.people) + " people, food and water for about " +
                     std::to_string((int)d.minutes) + " minutes.");
}
const char* Game::QuartersStatus(int qi) const {
    const Building& q = buildings[qi];
    if (q.residents > 0 && q.food <= 0) return "No food: people are starving";
    if (q.residents > 0 && q.water <= 0) return "No water: people are dying of thirst";
    if (q.residents >= q.Homes()) return "Full: build more living quarters to grow";
    if (q.food < (q.residents + 1) * EAT_RATE * RESERVE_TIME) return "Food is low: no new people";
    if (q.water < (q.residents + 1) * DRINK_RATE * RESERVE_TIME) return q.target < 0 ? "Water is low (no pipeline to water tanks): no new people" : "Water is low: no new people";
    if (!q.staffed) return !q.staffOn && !q.crew ? "Staffing switched off: no new people" : !q.crew ? "No workers: no new people"
                         : !q.powerOn ? "Switched off from the grid: no new people" : "No power: no new people";
    return "";
}

int64_t Game::Stock(int e) const {
    int64_t s = supplies[e];
    for (const Building& b : buildings) if (b.alive && (b.type == B_WAREHOUSE || b.type == B_PROCESSOR)) s += b.mat[e];
    return s;
}
int64_t Game::PartStock(int p) const {
    int64_t s = supplyParts[p];
    for (const Building& b : buildings) if (b.alive && (b.type == B_DEPOT || IsShop(b.type))) s += b.parts[p];
    return s;
}

int64_t Game::FoodStock() const {
    int64_t s = 0;
    for (size_t i = 0; i < buildings.size(); i++) {
        const Building& b = buildings[i];
        if (b.alive && (b.type == B_FOODSTORE || (b.type == B_GREENHOUSE && GHasStore((int)i)))) s += b.food;
    }
    return s;
}

std::string Game::Afford(const Cost& c) const {
    std::string miss;
    for (int e = 0; e < E_COUNT; e++)
        if (Stock(e) < c.m[e]) {
            if (!miss.empty()) miss += ", ";
            miss += std::to_string(c.m[e] - Stock(e)) + " " + ELEM_NAME[e];
        }
    for (int p = 0; p < P_COUNT; p++)
        if (PartStock(p) < c.p[p]) {
            if (!miss.empty()) miss += ", ";
            miss += std::to_string(c.p[p] - PartStock(p)) + " " + PART_NAME[p];
        }
    return miss.empty() ? "" : "Missing " + miss;
}

void Game::Pay(const Cost& c) {
    for (int e = 0; e < E_COUNT; e++) {
        int64_t need = c.m[e];
        int64_t t = std::min(need, supplies[e]);
        supplies[e] -= t; need -= t;
        for (int src : {B_WAREHOUSE, B_PROCESSOR})  // storage first, then straight from the foundries
            for (Building& b : buildings) {
                if (need <= 0) break;
                if (!b.alive || b.type != src) continue;
                t = std::min(need, b.mat[e]);
                b.mat[e] -= t; need -= t;
            }
    }
    for (int p = 0; p < P_COUNT; p++) {  // parts: lander first, then parts depots, then straight from the shops
        int64_t need = c.p[p];
        int64_t t = std::min(need, supplyParts[p]);
        supplyParts[p] -= t; need -= t;
        for (int pass = 0; pass < 2; pass++) for (Building& b : buildings) {
            if (need <= 0) break;
            if (!b.alive || (pass == 0 ? b.type != B_DEPOT : !IsShop(b.type))) continue;
            t = std::min(need, b.parts[p]);
            b.parts[p] -= t; need -= t;
        }
    }
}

void Game::Refund(const Cost& c, int percent) {
    for (int e = 0; e < E_COUNT; e++) supplies[e] += c.m[e] * percent / 100;
    for (int p = 0; p < P_COUNT; p++) supplyParts[p] += c.p[p] * percent / 100;
}

uint8_t Game::TopMat(int x, int y) const {
    int t = map->Top(x, y);
    return t > 0 ? map->At(x, y, t - 1).mat : (uint8_t)M_EMPTY;
}

int Game::Neighbours(int x, int y, int out[6][2]) {
    static const int EVEN[6][2] = {{1, 0}, {-1, 0}, {0, -1}, {-1, -1}, {0, 1}, {-1, 1}};
    static const int ODD[6][2] = {{1, 0}, {-1, 0}, {1, -1}, {0, -1}, {1, 1}, {0, 1}};
    const int(*d)[2] = (y & 1) ? ODD : EVEN;
    for (int i = 0; i < 6; i++) { out[i][0] = x + d[i][0]; out[i][1] = y + d[i][1]; }
    return 6;
}

static bool IsNeighbour(int x0, int y0, int x1, int y1) {
    int n[6][2];
    Game::Neighbours(x0, y0, n);
    for (auto& p : n) if (p[0] == x1 && p[1] == y1) return true;
    return false;
}

// Move `amount` units from src to dst, keeping src's proportions.
static int64_t TakeProportional(int64_t* src, int64_t amount, int64_t* dst) {
    int64_t total = 0;
    for (int e = 0; e < E_COUNT; e++) total += src[e];
    amount = std::min(amount, total);
    if (amount <= 0) return 0;
    int64_t take[E_COUNT], given = 0;
    for (int e = 0; e < E_COUNT; e++) { take[e] = src[e] * amount / total; given += take[e]; }
    while (given < amount) {  // hand out the rounding remainder
        int best = -1;
        for (int e = 0; e < E_COUNT; e++)
            if (src[e] - take[e] > 0 && (best < 0 || src[e] - take[e] > src[best] - take[best])) best = e;
        if (best < 0) break;
        take[best]++; given++;
    }
    for (int e = 0; e < E_COUNT; e++) { src[e] -= take[e]; dst[e] += take[e]; }
    return given;
}

// ----------------------------------------------------------------- rules
bool Game::Walkable(int type, int x, int y) const {
    if (!In(x, y) || occ[Idx(x, y)] >= 0 || (siteMask[Idx(x, y)] & SM_BUILDING) || Level(x, y) <= 0 || TopMat(x, y) == M_WATER) return false;
    if (pipe[Idx(x, y)] && !road[Idx(x, y)]) return false;  // can't cross a pipeline except over a road
    return OffRoad(type) || road[Idx(x, y)];
}

bool Game::CanStep(int type, int x0, int y0, int x1, int y1) const {
    if (!Walkable(type, x1, y1)) return false;
    int d = std::abs(Level(x1, y1) - Level(x0, y0));
    bool bothRoad = road[Idx(x0, y0)] && road[Idx(x1, y1)];
    if (bothRoad && d <= CLIMB_ROAD) return true;
    return OffRoad(type) && d <= CLIMB_OFFROAD;
}

void Game::AnchorFor(int type, int tx, int ty, int& ax, int& ay) {
    if (BSPEC[type].nAx > 0) { ax = tx; ay = ty; }
    else { ax = tx - BSPEC[type].w / 2; ay = ty - BSPEC[type].h / 2; }
}

// Footprint tiles. rot (0-5) turns the shape in 60 degree steps around its
// centre tile (the anchor for clusters, the middle tile for rectangles).
bool Game::Footprint(int type, int x, int y, std::vector<int>& tiles, int rot) const {
    tiles.clear();
    const BuildingSpec& bs = BSPEC[type];
    std::vector<std::pair<int, int>> pts;  // offset coordinates before turning
    int cx = x, cy = y;
    if (bs.nAx > 0) {
        int aq = x - (y - (y & 1)) / 2;
        for (int k = 0; k < bs.nAx; k++) {
            int q = aq + bs.ax[k][0], r = y + bs.ax[k][1];
            pts.push_back({q + (r - (r & 1)) / 2, r});
        }
    } else {
        for (int j = 0; j < bs.h; j++)
            for (int i = 0; i < bs.w; i++) pts.push_back({x + i, y + j});
        cx = x + bs.w / 2;
        cy = y + bs.h / 2;
    }
    rot = ((rot % 6) + 6) % 6;
    int cq = cx - (cy - (cy & 1)) / 2, cr = cy;
    for (auto& pt : pts) {
        int q = pt.first - (pt.second - (pt.second & 1)) / 2 - cq, r = pt.second - cr;
        for (int k = 0; k < rot; k++) { int nq = -r, nr = q + r; q = nq; r = nr; }  // 60 degrees in axial coordinates
        int ry = cr + r, rx = cq + q + (ry - (ry & 1)) / 2;
        if (!In(rx, ry)) return false;
        tiles.push_back(Idx(rx, ry));
    }
    return true;
}

// Another unit stands on (x,y), or a higher-priority unit is stepping into it.
bool Game::Occupied(int x, int y, int self) const {
    int idx = Idx(x, y);
    for (const Unit& o : units) {
        if (!o.alive || o.id == self) continue;
        if (o.x == x && o.y == y) return true;
        if (o.Moving() && o.blockT <= 0 && o.path[o.pathPos] == idx && (self < 0 || o.id < self)) return true;
    }
    return false;
}

int Game::BlockerAt(int idx, int self) const {
    for (const Unit& o : units)
        if (o.alive && o.id != self && Idx(o.x, o.y) == idx) return o.id;
    for (const Unit& o : units)
        if (o.alive && o.id != self && o.Moving() && o.blockT <= 0 && o.path[o.pathPos] == idx && (self < 0 || o.id < self)) return o.id;
    return -1;
}

int Game::UnitAt(int x, int y) const {
    for (size_t i = 0; i < units.size(); i++)
        if (units[i].alive && units[i].x == x && units[i].y == y) return (int)i;
    return -1;
}

std::string Game::GroundCheck(int type, int x, int y, int rot, bool sitesBlock) const {
    std::vector<int> t;
    if (!Footprint(type, x, y, t, rot)) return "Too close to the map edge";
    int lvl = map->Top(t[0] % W(), t[0] / W());
    for (int i : t) {
        int tx = i % W(), ty = i / W();
        if (occ[i] >= 0) return "Overlaps another building";
        if (road[i]) return "Overlaps a road";
        if (pipe[i]) return "Overlaps a pipeline";
        if (sitesBlock && siteMask[i]) return siteMask[i] & SM_BUILDING ? "Overlaps a building site" : "Overlaps a road or pipeline being built";
        uint8_t m = TopMat(tx, ty);
        if (DrawsWater(type)) {
            if (m != M_WATER) return type == B_INTAKE ? "Must stand on liquid water" : "All 3 tiles must be liquid water";
            if (Level(tx, ty) != lvl) return "Tiles must be at the same water level";
        } else if (MeltsIce(type)) {
            if (m != M_ICE || map->At(tx, ty, Level(tx, ty) - 1).units == 0) return type == B_ICEDRILL ? "Must stand on ice (not melted)" : "All 3 tiles must be ice (not melted)";
            if (Level(tx, ty) != lvl) return "Ice is uneven";
        } else {
            if (m != M_GROUND && m != M_BEDROCK && m != M_ICE) return "Needs ground or ice (not water)";
            if (Level(tx, ty) != lvl) return "Ground is uneven";
        }
        if (UnitAt(tx, ty) >= 0) return "A unit is in the way";
    }
    return "";
}

std::string Game::CanPlaceBuilding(int type, int x, int y, int rot, int level) const {
    if (!Unlocked(type)) return std::string("Needs research: ") + TECH[UnlockTech(type)].name;
    if (type == B_WIND && map->body != BODY_PLANET) return "Wind turbines need air: planets only";
    std::string why = GroundCheck(type, x, y, rot, true);
    if (!why.empty()) return why;
    if (level < 1 || level > MaxLevel(TK_BUILDING, type)) return "Level " + std::to_string(level) + " is not researched yet";
    return Afford(BuildCost(TK_BUILDING, type, level));
}

int Game::PlaceBuilding(int type, int x, int y, int rot, int level) {
    if (!CanPlaceBuilding(type, x, y, rot, level).empty()) return -1;
    Pay(BuildCost(TK_BUILDING, type, level));
    return AddBuilding(type, x, y, rot, level);
}

// ------------------------------------------------------------ construction
int Game::Crews() const {
    return 1 + std::max(0, Population() - Employed()) / CREW_PEOPLE;
}
float Game::BuildTime(int type, int level) const {
    return BUILD_TIME[type] * (1.0f + 0.1f * (level - 1));
}
void Game::RebuildSiteMask() {
    std::fill(siteMask.begin(), siteMask.end(), 0);
    std::vector<int> fp;
    for (const Site& s : sites) {
        if (s.kind == SITE_BUILDING) { if (Footprint(s.type, s.x, s.y, fp, s.rot)) for (int i : fp) siteMask[i] |= SM_BUILDING; }
        else if (s.kind == SITE_ROAD) siteMask[Idx(s.x, s.y)] |= SM_ROAD;
        else if (s.kind == SITE_PIPE) siteMask[Idx(s.x, s.y)] |= SM_PIPE;
    }
}
int Game::SiteAt(int x, int y, int bits) const {
    if (!In(x, y) || !(siteMask[Idx(x, y)] & bits)) return -1;
    std::vector<int> fp;
    for (size_t k = 0; k < sites.size(); k++) {
        const Site& s = sites[k];
        if (s.kind == SITE_ROAD && (bits & SM_ROAD) && s.x == x && s.y == y) return (int)k;
        if (s.kind == SITE_PIPE && (bits & SM_PIPE) && s.x == x && s.y == y) return (int)k;
        if (s.kind == SITE_BUILDING && (bits & SM_BUILDING) && Footprint(s.type, s.x, s.y, fp, s.rot))
            for (int i : fp) if (i == Idx(x, y)) return (int)k;
    }
    return -1;
}
int Game::UpgradeSite(int b) const {
    for (size_t k = 0; k < sites.size(); k++) if (sites[k].kind == SITE_UPGRADE && sites[k].bld == b) return (int)k;
    return -1;
}
void Game::CancelSite(int i, bool refund) {
    if (i < 0 || i >= (int)sites.size()) return;
    Site s = sites[i];
    sites.erase(sites.begin() + i);
    if (refund) {
        if (s.kind == SITE_BUILDING) Refund(BuildCost(TK_BUILDING, s.type, s.level), 100);
        else if (s.kind == SITE_ROAD) Refund(ROAD_COST, 100);
        else if (s.kind == SITE_PIPE) Refund(PIPE_COST, 100);
        else Refund(UpgradeCost(TK_BUILDING, s.type, s.level), 100);
    }
    if (s.kind == SITE_UPGRADE && s.bld >= 0 && s.bld < (int)buildings.size()) buildings[s.bld].upgrading = false;
    RebuildSiteMask();
}
std::string Game::StartBuilding(int type, int x, int y, int rot, int level) {
    std::string why = CanPlaceBuilding(type, x, y, rot, level);
    if (!why.empty()) return why;
    Pay(BuildCost(TK_BUILDING, type, level));
    Site s;
    s.kind = SITE_BUILDING; s.type = type; s.x = x; s.y = y; s.rot = ((rot % 6) + 6) % 6; s.level = level;
    s.total = s.left = BuildTime(type, level);
    sites.push_back(s);
    RebuildSiteMask();
    return "";
}
std::string Game::StartRoad(int x, int y) {
    std::string why = CanPlaceRoad(x, y);
    if (!why.empty()) return why;
    Pay(ROAD_COST);
    Site s;
    s.kind = SITE_ROAD; s.x = x; s.y = y; s.total = s.left = ROAD_BUILD_TIME;
    sites.push_back(s);
    siteMask[Idx(x, y)] |= SM_ROAD;
    return "";
}
std::string Game::StartPipe(int x, int y) {
    std::string why = CanPlacePipe(x, y);
    if (!why.empty()) return why;
    Pay(PIPE_COST);
    Site s;
    s.kind = SITE_PIPE; s.x = x; s.y = y; s.total = s.left = PIPE_BUILD_TIME;
    sites.push_back(s);
    siteMask[Idx(x, y)] |= SM_PIPE;
    return "";
}
// Crews work on the oldest sites first; each crew on one site at a time.
void Game::UpdateSites(float dt) {
    int crews = Crews();
    bool changed = false;
    for (size_t k = 0; k < sites.size();) {
        Site& s = sites[k];
        s.active = (int)k < crews;
        if (!s.active) { k++; continue; }
        s.left -= dt;
        if (s.left > 0) { k++; continue; }
        Site done = s;
        sites.erase(sites.begin() + k);
        changed = true;
        crews--;  // the crew moves on next update
        if (done.kind == SITE_ROAD) { road[Idx(done.x, done.y)] = 1; netDirty = true; }
        else if (done.kind == SITE_PIPE) { pipe[Idx(done.x, done.y)] = 1; netDirty = true; }
        else if (done.kind == SITE_UPGRADE) {
            if (done.bld >= 0 && done.bld < (int)buildings.size() && buildings[done.bld].alive) {
                Building& b = buildings[done.bld];
                b.upgrading = false;
                b.level = std::max(b.level, done.level);
                netDirty = true;
                events.push_back(std::string(BSPEC[b.type].name) + " upgraded to level " + std::to_string(b.level) + ".");
            }
        } else {
            RebuildSiteMask();  // without this site
            std::string why = GroundCheck(done.type, done.x, done.y, done.rot, false);
            if (why.find("unit") != std::string::npos) {  // a unit drove onto it: finish when it has left
                sites.insert(sites.begin() + k, done);
                sites[k].left = 0.5f;
                k++;
                continue;
            }
            if (!why.empty()) {
                Refund(BuildCost(TK_BUILDING, done.type, done.level), 100);
                events.push_back(std::string(BSPEC[done.type].name) + ": construction stopped (" + why + "). Its materials went back to the stock.");
            } else {
                AddBuilding(done.type, done.x, done.y, done.rot, done.level);
                events.push_back(std::string(BSPEC[done.type].name) + " finished.");
            }
        }
    }
    if (changed) RebuildSiteMask();
}

int Game::AddBuilding(int type, int x, int y, int rot, int level) {
    std::vector<int> t;
    Footprint(type, x, y, t, rot);
    Building b;
    b.type = type; b.x = x; b.y = y; b.rot = ((rot % 6) + 6) % 6; b.level = level;
    b.groundLevel = Level(t[0] % W(), t[0] / W());
    buildings.push_back(b);
    int id = (int)buildings.size() - 1;
    for (int i : t) occ[i] = id;
    netDirty = true;
    layoutRev++;
    AssignWorkers();
    return id;
}

std::string Game::CanPlaceRoad(int x, int y) const {
    if (!In(x, y)) return "Outside the map";
    if (occ[Idx(x, y)] >= 0) return "A building is there";
    if (siteMask[Idx(x, y)] & SM_BUILDING) return "A building is being built there";
    if (road[Idx(x, y)] || (siteMask[Idx(x, y)] & SM_ROAD)) return "Already a road";
    if (TopMat(x, y) == M_WATER) return "Can't build a road on water";
    return Afford(ROAD_COST);
}

std::string Game::CanPlacePipe(int x, int y) const {
    if (!In(x, y)) return "Outside the map";
    if (occ[Idx(x, y)] >= 0) return "A building is there";
    if (siteMask[Idx(x, y)] & SM_BUILDING) return "A building is being built there";
    if (pipe[Idx(x, y)] || (siteMask[Idx(x, y)] & SM_PIPE)) return "Already a pipeline";
    if (!road[Idx(x, y)] && UnitAt(x, y) >= 0) return "A unit is in the way";
    return Afford(PIPE_COST);
}

bool Game::PlacePipe(int x, int y) {
    if (!CanPlacePipe(x, y).empty()) return false;
    pipe[Idx(x, y)] = 1;
    Pay(PIPE_COST);
    netDirty = true;
    return true;
}

bool Game::PlaceRoad(int x, int y) {
    if (!CanPlaceRoad(x, y).empty()) return false;
    road[Idx(x, y)] = 1;
    Pay(ROAD_COST);
    return true;
}

bool Game::Bulldoze(int x, int y) {
    if (!In(x, y)) return false;
    int b = occ[Idx(x, y)];
    if (b >= 0) { DestroyBuilding(b, true); return true; }
    // sites not finished yet: everything paid comes back
    for (int bits : {(int)SM_BUILDING, (int)SM_ROAD, (int)SM_PIPE}) {
        int s = SiteAt(x, y, bits);
        if (s >= 0) { CancelSite(s, true); return true; }
    }
    if (road[Idx(x, y)]) { road[Idx(x, y)] = 0; Refund(ROAD_COST); return true; }
    if (pipe[Idx(x, y)]) { pipe[Idx(x, y)] = 0; Refund(PIPE_COST); netDirty = true; return true; }
    return false;
}

void Game::DestroyBuilding(int b, bool refund) {
    if (StoreType(buildings[b].type) && Linked(b))  // the rest of the group keeps the stock (as much as fits)
        for (int m : Members(b)) if (m != b && buildings[m].alive && buildings[m].type == buildings[b].type) { Gather(m); break; }
    buildings[b].alive = false;
    if (MeltsIce(buildings[b].type)) {  // used-up ice under it is gone
        std::vector<int> fp;
        Footprint(buildings[b].type, buildings[b].x, buildings[b].y, fp, buildings[b].rot);
        for (int i : fp) {
            int x = i % W(), y = i / W();
            if (TopMat(x, y) == M_ICE && map->At(x, y, Level(x, y) - 1).units == 0) {
                map->At(x, y, Level(x, y) - 1) = Voxel();
                map->RecomputeTop(x, y);
                map->revision++;
            }
        }
    }
    layoutRev++;
    for (int s = UpgradeSite(b); s >= 0; s = UpgradeSite(b)) CancelSite(s, refund);
    if (buildings[b].type == B_QUARTERS) { homeless += buildings[b].residents; buildings[b].residents = 0; }
    if (refund) Refund(BuildCost(TK_BUILDING, buildings[b].type, buildings[b].level));
    if (refund && buildings[b].type == B_ASSEMBLY && buildings[b].job >= 0) CancelOrder(b, -1);  // the vehicle not finished: all back
    for (int& o : occ) if (o == b) o = -1;
    for (Unit& u : units) {
        if (!u.alive) continue;
        if (u.pref == b) u.pref = -1;
        if (u.dest == b) u.dest = -1;
        if (u.src == b) u.src = -1;
        if (u.pickup == b) { u.pickup = -1; u.note = "Its pickup facility was removed: back to any"; }
        if (u.bld == b || u.goalBld == b) { u.bld = u.goalBld = -1; u.path.clear(); u.pathPos = 0; u.state = S_IDLE; u.note = "Its building was removed"; }
    }
    netDirty = true;
}

std::string Game::CanPlaceUnit(int type, int x, int y, int level) const {
    if (!In(x, y)) return "Outside the map";
    if (occ[Idx(x, y)] >= 0) return "A building is there";
    if (siteMask[Idx(x, y)] & SM_BUILDING) return "A building is being built there";
    if (TopMat(x, y) == M_WATER) return "Can't place a unit on water";
    if (type == U_TRANSPORT && !road[Idx(x, y)]) return "Transports must be placed on a road";
    if (!Walkable(type, x, y)) return "Units can't stand there";
    if (UnitAt(x, y) >= 0) return "Another unit is there";
    if (level < 1 || level > MaxLevel(TK_UNIT, type)) return "Level " + std::to_string(level) + " is not researched yet";
    return Afford(BuildCost(TK_UNIT, type, level));
}

int Game::AddUnit(int type, int x, int y, int level) {
    if (!CanPlaceUnit(type, x, y, level).empty()) return -1;
    Pay(BuildCost(TK_UNIT, type, level));
    return SpawnUnit(type, x, y, level);
}
int Game::SpawnUnit(int type, int x, int y, int level) {
    Unit u;
    u.type = type; u.x = x; u.y = y; u.level = level;
    u.id = (int)units.size();
    units.push_back(u);
    AssignWorkers();
    return (int)units.size() - 1;
}

void Game::RemoveUnit(int u) {
    if (u >= 0 && u < (int)units.size() && units[u].alive) { units[u].alive = false; Refund(BuildCost(TK_UNIT, units[u].type, units[u].level)); }
}

std::string Game::CommandDig(int ui, int x, int y) {
    Unit& u = units[ui];
    if (u.type != U_HARVESTER) return "Only harvesters can dig";
    if (!In(x, y)) return "Outside the map";
    if (occ[Idx(x, y)] >= 0) return "Can't dig under a building";
    if (siteMask[Idx(x, y)]) return "Can't dig where something is being built";
    if (road[Idx(x, y)]) return "Can't dig under a road";
    if (pipe[Idx(x, y)]) return "Can't dig under a pipeline";
    uint8_t m = TopMat(x, y);
    if (m == M_BEDROCK) return "Bottom layer: nothing can be harvested";
    if (m != M_GROUND) return "Harvesters dig ground only (not ice or water)";
    u.digX = x; u.digY = y;
    u.note.clear();
    if ((int)u.ore.size() >= u.OreCap()) PlanUnload(u); else Plan(u, S_TO_DIG);
    return u.state == S_WAITING ? u.note : "";
}

bool Game::Gradeable(int x, int y, int self) const {
    if (!In(x, y)) return false;
    int i = Idx(x, y);
    if (occ[i] >= 0 || road[i] || pipe[i] || siteMask[i]) return false;
    if (BlockerAt(i, self) >= 0) return false;
    if (map->Top(x, y) != map->GroundHeight(x, y)) return false;  // under water
    return TopMat(x, y) == M_GROUND || TopMat(x, y) == M_ICE;  // ice can be covered, not cut
}

std::string Game::CommandGrade(int ui, int x, int y) {
    Unit& u = units[ui];
    if (u.type != U_GRADER) return "Only graders level the ground";
    if (!In(x, y)) return "Outside the map";
    int i = Idx(x, y);
    if (occ[i] >= 0) return "Choose open ground, not a building";
    if (map->Top(x, y) != map->GroundHeight(x, y)) return "Choose dry ground, not water";
    if (TopMat(x, y) != M_GROUND && TopMat(x, y) != M_ICE) return "Choose ground or ice";
    u.gradeX = x; u.gradeY = y; u.gradeH = map->GroundHeight(x, y);
    u.note.clear();
    Plan(u, S_TO_GRADE);
    return u.state == S_WAITING ? u.note : "";
}

int Game::PickupJob(int t) {
    return t == B_PROCESSOR ? JOB_MATERIALS : t == B_WAREHOUSE ? JOB_ORGANICS : t == B_GREENHOUSE ? JOB_FOOD
         : t == B_FOODSTORE ? JOB_QUARTERS : IsShop(t) ? JOB_PARTS : -1;
}

std::string Game::CommandPickup(int ui, int b) {
    Unit& u = units[ui];
    if (u.type != U_TRANSPORT) return "Only transports pick up";
    if (b >= 0 && (!buildings[b].alive || PickupJob(buildings[b].type) < 0))
        return "Transports pick up from an ore processor, a warehouse, a greenhouse, a food storage or a machine shop";
    u.pickup = b;
    if (b >= 0) u.mode = PickupJob(buildings[b].type);
    if (u.Cargo() == 0 && (u.state == S_TO_PICKUP || u.state == S_LOADING || u.state == S_WAITING || u.state == S_IDLE)) {
        u.path.clear(); u.pathPos = 0; u.bld = -1; u.dest = -1;
        u.state = S_IDLE; u.timer = 1; u.note.clear();
    }
    return "";
}

std::string Game::CommandPrefer(int ui, int b) {
    Unit& u = units[ui];
    if (u.type != U_HARVESTER) return "Only harvesters use ore processors";
    if (b >= 0 && (!buildings[b].alive || buildings[b].type != B_PROCESSOR)) return "That is not an ore processor";
    u.pref = b;
    return "";
}

void Game::Trash(int b, int elem, int64_t amount) {
    if (StoreType(buildings[b].type)) Gather(b);
    Building& B = buildings[b];
    for (int e = 0; e < E_COUNT; e++) {
        if (elem >= 0 && e != elem) continue;
        int64_t t = std::min(amount, B.mat[e]);
        B.mat[e] -= t;
        trashed[e] += t;
    }
}

bool Game::AdjacentToBuilding(int b, int x, int y) const {
    if (!In(x, y) || occ[Idx(x, y)] == b) return false;
    int n[6][2];
    Neighbours(x, y, n);
    for (auto& p : n) if (In(p[0], p[1]) && occ[Idx(p[0], p[1])] == b) return true;
    return false;
}

// A building of `type` touching tile (x,y); needStock: processor with materials / warehouse with room
int Game::AdjacentBuilding(int type, int x, int y, bool needStock) const {
    int n[6][2];
    Neighbours(x, y, n);
    int best = -1;
    for (auto& p : n) {
        if (!In(p[0], p[1])) continue;
        int b = occ[Idx(p[0], p[1])];
        if (b < 0 || buildings[b].type != type || !buildings[b].alive) continue;
        if (needStock) {
            const Building& B = buildings[b];
            if (type == B_PROCESSOR && B.Total() <= 0) continue;
            if (type == B_WAREHOUSE && B.Total() >= B.Cap()) continue;
        }
        if (best < 0 || buildings[b].Total() > buildings[best].Total()) best = b;
    }
    return best;
}

// ----------------------------------------------------------- pathfinding
template <class Goal>
bool Game::FindPath(int type, int sx, int sy, Goal goal, std::vector<int>& out, int self) const {
    out.clear();
    if (goal(sx, sy)) return true;
    const int N = W() * H();
    std::vector<int> g(N, -1), parent(N, -1);
    using Node = std::pair<int, int>;  // (cost, tile)
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> open;
    int start = Idx(sx, sy);
    // Traffic: other units make tiles dearer instead of closing them, so a longer road is
    // taken when the short one is jammed, and a route is still found through a crowd.
    // A step costs 10; a parked unit +80 (a detour up to 8 tiles longer is preferred),
    // a moving one +20, a tile on another unit's next few steps +4.
    std::vector<uint16_t> pen;
    if (self >= 0) {
        pen.assign((size_t)N, 0);
        for (const Unit& o : units) {
            if (!o.alive || o.id == self) continue;
            int oi = Idx(o.x, o.y);
            pen[oi] = (uint16_t)std::min(60000, pen[oi] + (o.Moving() && o.staffed ? 20 : 80));
            for (size_t k = o.pathPos; k < o.path.size() && k < o.pathPos + 6; k++) pen[o.path[k]] = (uint16_t)std::min(60000, pen[o.path[k]] + 4);
        }
    }
    g[start] = 0;
    open.push({0, start});
    int found = -1, expanded = 0;
    while (!open.empty() && expanded < N) {
        auto [f, cur] = open.top();
        open.pop();
        int cx = cur % W(), cy = cur / W();
        if (f != g[cur]) continue;  // stale queue entry
        expanded++;
        if (goal(cx, cy)) { found = cur; break; }
        int n[6][2];
        Neighbours(cx, cy, n);
        for (auto& p : n) {
            if (!In(p[0], p[1]) || !CanStep(type, cx, cy, p[0], p[1])) continue;
            int ni = Idx(p[0], p[1]);
            if (ni == avoidTile) continue;
            int cost = g[cur] + 10 + (self >= 0 ? pen[ni] : 0);
            if (g[ni] >= 0 && g[ni] <= cost) continue;
            g[ni] = cost;
            parent[ni] = cur;
            open.push({g[ni], ni});
        }
    }
    if (found < 0) return false;
    for (int t = found; t != start; t = parent[t]) out.push_back(t);
    std::reverse(out.begin(), out.end());
    return true;
}

bool Game::ProcHasSpace(int b) const {
    return b >= 0 && buildings[b].alive && buildings[b].type == B_PROCESSOR && (int)buildings[b].queue.size() < PROC_ORE_CAP;
}

bool Game::PathToBuilding(const Unit& u, int b, std::vector<int>& out) const {
    return FindPath(u.type, u.x, u.y, [&](int x, int y) { return AdjacentToBuilding(b, x, y); }, out, u.id);
}

// Harvester: preferred processor if it has room, else the nearest one with room,
// else wait at the preferred (or nearest) one.
void Game::PlanUnload(Unit& u, int exclude) {
    std::vector<int> p;
    int goal = -1;
    bool prefOk = u.pref >= 0 && buildings[u.pref].alive && u.pref != exclude;
    if (prefOk && ProcHasSpace(u.pref) && PathToBuilding(u, u.pref, p)) goal = u.pref;
    if (goal < 0) {
        int found = -1;
        bool ok = FindPath(u.type, u.x, u.y, [&](int x, int y) {
            int n[6][2];
            Neighbours(x, y, n);
            if (!In(x, y) || occ[Idx(x, y)] >= 0) return false;
            for (auto& q : n) {
                if (!In(q[0], q[1])) continue;
                int b = occ[Idx(q[0], q[1])];
                if (b >= 0 && b != exclude && ProcHasSpace(b)) { found = b; return true; }
            }
            return false;
        }, p, u.id);
        if (ok) goal = found;
    }
    if (goal < 0 && exclude >= 0) return;  // looking for an alternative: none, keep waiting
    if (goal < 0 && prefOk && PathToBuilding(u, u.pref, p)) goal = u.pref;
    if (goal < 0) {
        Plan(u, S_TO_UNLOAD);  // any processor, full or not
        return;
    }
    u.state = S_TO_UNLOAD;
    u.goalBld = goal;
    u.note.clear();
    u.path = std::move(p);
    u.pathPos = 0;
    u.stepT = 0;
    u.timer = 0;
    if (u.path.empty()) Arrived(u);
}

bool Game::PathFor(const Unit& u, int state, std::vector<int>& out) const {
    switch (state) {
        case S_TO_DIG:
            return FindPath(u.type, u.x, u.y, [&](int x, int y) {
                return IsNeighbour(x, y, u.digX, u.digY);
            }, out, u.id);
        case S_TO_UNLOAD:
            return FindPath(u.type, u.x, u.y, [&](int x, int y) {
                return AdjacentBuilding(B_PROCESSOR, x, y, false) >= 0;
            }, out, u.id);
        case S_TO_GRADE: {  // just outside the area (or on it, when that is the only way)
            int r = u.gradeR + 1;
            if (FindPath(u.type, u.x, u.y, [&](int x, int y) { return HexDist(x, y, u.gradeX, u.gradeY) == r; }, out, u.id)) return true;
            return FindPath(u.type, u.x, u.y, [&](int x, int y) { return HexDist(x, y, u.gradeX, u.gradeY) <= r; }, out, u.id);
        }
        case S_TO_PICKUP:
        case S_TO_DROP:
            return FindPath(u.type, u.x, u.y, [&](int x, int y) {
                return road[Idx(x, y)] && AdjacentFor(u, state, x, y) >= 0;
            }, out, u.id);
    }
    return false;
}

void Game::Wait(Unit& u, int retryState, const std::string& why) {
    u.state = S_WAITING;
    u.retry = retryState;
    u.timer = 0;
    u.note = why;
    u.path.clear();
    u.pathPos = 0;
}

void Game::Plan(Unit& u, int state) {
    u.path.clear();
    u.pathPos = 0;
    u.stepT = 0;
    u.bld = -1;
    if (state == S_IDLE) { u.state = S_IDLE; return; }
    std::vector<int> p;
    if (!PathFor(u, state, p)) {
        const char* why = "No route";
        if (state == S_TO_DIG || state == S_TO_GRADE) why = "Can't reach the target (too steep, or blocked)";
        if (state == S_TO_UNLOAD) why = "No ore processor it can reach";
        if (state == S_TO_PICKUP) why = u.job == JOB_FOOD ? "No greenhouse with food on its road network"
                                      : u.job == JOB_ORGANICS ? "No warehouse with organics on its road network"
                                      : u.job == JOB_PARTS ? "No machine shop with parts on its road network"
                                      : "No processor with materials on its road network";
        if (state == S_TO_DROP) why = u.job == JOB_FOOD ? "No food storage with room on its road network"
                                    : u.job == JOB_ORGANICS ? "Can't reach a greenhouse that needs organics"
                                    : u.job == JOB_PARTS ? "No parts depot with room on its road network"
                                    : "No warehouse with room on its road network";
        Wait(u, state, why);
        return;
    }
    u.state = state;
    u.note.clear();
    u.path = std::move(p);
    if (u.path.empty()) Arrived(u);
}

// Look for another way to the same goal that does not use the blocked tile.
bool Game::Detour(Unit& u, int blocked) {
    if (u.state != S_TO_DIG && u.state != S_TO_UNLOAD && u.state != S_TO_PICKUP && u.state != S_TO_DROP && u.state != S_TO_GRADE) return false;
    Unit keep = u;
    avoidTile = blocked;
    if (u.state == S_TO_UNLOAD) PlanUnload(u); else Plan(u, u.state);
    avoidTile = -1;
    if (u.state == S_WAITING || u.path.empty() || u.path[0] == blocked) { u = keep; return false; }
    return true;
}

bool Game::CanYield(const Unit& o) const {
    if (o.Moving() || o.holdT > 0) return false;
    if (!o.staffed) return true;  // no crew: it gets towed aside
    return o.state == S_IDLE || o.state == S_WAITING;
}

// Move `m` one tile to a free spot that is not on `other`'s way; after a short pause it
// plans its trip again (if it had one). Returns false when there is no room.
bool Game::StepAside(Unit& m, const Unit& other) {
    int n[6][2];
    Neighbours(m.x, m.y, n);
    int best = -1, bestScore = 1 << 30;
    for (auto& p : n) {
        if (!In(p[0], p[1]) || !CanStep(m.type, m.x, m.y, p[0], p[1])) continue;
        int ni = Idx(p[0], p[1]);
        if (BlockerAt(ni, m.id) >= 0) continue;
        int score = 0;
        if (ni == Idx(other.x, other.y)) continue;
        for (size_t k = other.pathPos; k < other.path.size() && k < other.pathPos + 8; k++)
            if (other.path[k] == ni) score += 100 - (int)(k - other.pathPos);  // the nearer on its way, the worse
        for (const Unit& o : units)  // and out of everyone else's next steps
            if (o.alive && o.id != m.id && o.Moving() && o.path[o.pathPos] == ni) score += 50;
        if (score < bestScore) { bestScore = score; best = ni; }
    }
    if (best < 0 || bestScore >= 100) return false;
    bool trip = m.state == S_TO_DIG || m.state == S_TO_UNLOAD || m.state == S_TO_PICKUP || m.state == S_TO_DROP || m.state == S_TO_GRADE;
    if (!m.staffed) { m.x = best % W(); m.y = best / W(); m.path.clear(); m.pathPos = 0; return true; }  // towed
    if (m.state == S_WAITING) { m.state = m.retry == S_TO_UNLOAD || m.retry == S_TO_DIG || m.retry == S_TO_GRADE ? m.retry : S_IDLE; trip = m.state != S_IDLE; }
    m.resume = trip ? m.state : -1;
    if (!trip) m.state = S_IDLE;
    m.path.assign(1, best);
    m.pathPos = 0;
    m.stepT = 0;
    m.blockT = 0;
    m.holdT = 0;
    m.note = "Making way for another unit";
    return true;
}

void Game::Arrived(Unit& u) {
    u.path.clear();
    u.pathPos = 0;
    u.timer = 0;
    switch (u.state) {
        case S_TO_DIG: u.state = S_DIGGING; break;
        case S_TO_GRADE: u.state = S_GRADING; break;
        case S_TO_UNLOAD:
            u.bld = (u.goalBld >= 0 && AdjacentToBuilding(u.goalBld, u.x, u.y)) ? u.goalBld : AdjacentBuilding(B_PROCESSOR, u.x, u.y, false);
            u.goalBld = -1;
            u.state = S_UNLOADING;
            break;
        case S_TO_PICKUP: u.bld = AdjacentFor(u, S_TO_PICKUP, u.x, u.y); u.state = S_LOADING; break;
        case S_TO_DROP: u.bld = AdjacentFor(u, S_TO_DROP, u.x, u.y); u.state = S_DROPPING; break;
    }
}

// ------------------------------------------------------------- simulation
void Game::UpdateHarvester(Unit& u, float dt) {
    switch (u.state) {
        case S_DIGGING: {
            if (u.digX < 0) { u.state = S_IDLE; break; }
            if (!IsNeighbour(u.x, u.y, u.digX, u.digY)) { Plan(u, S_TO_DIG); break; }
            int i = Idx(u.digX, u.digY);
            uint8_t m = TopMat(u.digX, u.digY);
            std::string stop;
            if (occ[i] >= 0 || road[i] || pipe[i]) stop = "Target is now under a road, pipeline or building";
            else if (m == M_BEDROCK) stop = "Reached the bottom layer";
            else if (m != M_GROUND) stop = "Reached ice or water: harvesters dig ground only";
            if (!stop.empty()) {
                u.digX = u.digY = -1;
                if (!u.ore.empty()) PlanUnload(u); else u.state = S_IDLE;
                u.note = stop;
                break;
            }
            u.timer += dt;
            while (u.timer >= u.DigTime() && TopMat(u.digX, u.digY) == M_GROUND) {
                u.timer -= u.DigTime();
                int z = Level(u.digX, u.digY) - 1;
                OreUnit o;
                for (int e = 0; e < E_COUNT; e++) o.pm[e] = map->At(u.digX, u.digY, z).pm[e];
                map->Harvest(u.digX, u.digY, z, 1);  // the tile disappears when it reaches 0
                u.ore.push_back(o);
                if ((int)u.ore.size() >= u.OreCap()) { PlanUnload(u); break; }
            }
            break;
        }
        case S_UNLOADING: {
            if (u.bld < 0 || !buildings[u.bld].alive || !AdjacentToBuilding(u.bld, u.x, u.y)) { PlanUnload(u); break; }
            Building& b = buildings[u.bld];
            while (!u.ore.empty() && (int)b.queue.size() < PROC_ORE_CAP) {
                b.queue.push_back(u.ore.back());
                u.ore.pop_back();
            }
            if (u.ore.empty()) {
                u.note.clear();
                Plan(u, u.digX >= 0 ? S_TO_DIG : S_IDLE);
            } else {
                u.note = "Waiting: the processor's ore queue is full";
                u.timer += dt;
                if (u.timer >= 5) { u.timer = 0; int cur = u.bld; PlanUnload(u, cur); if (u.state == S_UNLOADING) u.bld = cur; }
            }
            break;
        }
        case S_IDLE:
            if (!u.ore.empty() && u.digX < 0 && u.note.empty()) PlanUnload(u);
            break;
    }
}

// ------------------------------------------------------------- graders
// The grader levels every tile within gradeR of the centre to the centre's height, one
// tile step at a time. Cut ground is carried as fill for low tiles; when it has none and
// nothing in the area is high, it borrows from higher ground just outside the area.
void Game::UpdateGrader(Unit& u, float dt) {
    if (u.state == S_IDLE && u.gradeX >= 0 && u.note.empty()) { Plan(u, S_TO_GRADE); return; }
    if (u.state != S_GRADING) return;
    if (u.gradeX < 0) { u.state = S_IDLE; return; }
    if (HexDist(u.x, u.y, u.gradeX, u.gradeY) > u.gradeR + 2) { Plan(u, S_TO_GRADE); return; }
    u.timer += dt;
    if (u.timer < u.GradeTime()) return;
    u.timer = 0;
    int R = u.gradeR, cut = -1, cutD = 0, low = -1, lowD = 0, borrow = -1, borrowD = 0, skipped = 0;
    for (int y = u.gradeY - R - 2; y <= u.gradeY + R + 2; y++)
        for (int x = u.gradeX - R - 3; x <= u.gradeX + R + 3; x++) {
            int d = HexDist(x, y, u.gradeX, u.gradeY);
            if (d > R + 2 || !In(x, y)) continue;
            int h = map->GroundHeight(x, y);
            if (d > R) {  // borrow ring: only ground above the target height
                if (h > u.gradeH && (x != u.x || y != u.y) && Gradeable(x, y, u.id) && TopMat(x, y) == M_GROUND && h - u.gradeH > borrowD) { borrow = Idx(x, y); borrowD = h - u.gradeH; }
                continue;
            }
            if (h == u.gradeH) continue;
            if (!Gradeable(x, y, u.id)) { skipped++; continue; }
            if (h > u.gradeH && TopMat(x, y) != M_GROUND) { skipped++; continue; }  // ice is not moved
            if (h > u.gradeH && h - u.gradeH > cutD) { cut = Idx(x, y); cutD = h - u.gradeH; }
            if (h < u.gradeH && u.gradeH - h > lowD) { low = Idx(x, y); lowD = u.gradeH - h; }
        }
    auto lower = [&](int i) {
        int x = i % W(), y = i / W();
        map->SetGroundHeight(x, y, map->GroundHeight(x, y) - 1);
        u.fill = std::min(u.FillCap(), u.fill + 1);  // what does not fit is spread out of the way
    };
    if (low >= 0 && u.fill > 0) {
        int x = low % W(), y = low / W();
        map->SetGroundHeight(x, y, map->GroundHeight(x, y) + 1, true);  // ground, also over ice
        u.fill--;
    } else if (cut >= 0) lower(cut);
    else if (low >= 0 && borrow >= 0) lower(borrow);
    else if (low >= 0) { u.note = "Needs fill: no higher ground next to the area"; u.gradeX = u.gradeY = -1; u.state = S_IDLE; return; }
    else {
        u.note = skipped ? "Done (ice above the target, and tiles under roads, pipelines or units, were left)" : "Done: the ground is level";
        u.gradeX = u.gradeY = -1; u.state = S_IDLE; return;
    }
    netDirty = true;
}

// ------------------------------------------------------------- transports

// ---------------------------------------------------------- linked storage
static bool Links(int a, int b) {
    return (a == B_WAREHOUSE && b == B_WAREHOUSE) || (a == B_GREENHOUSE && b == B_GREENHOUSE) || (a == B_DEPOT && b == B_DEPOT) ||
           (a == B_FOODSTORE && b == B_FOODSTORE) ||
           (a == B_GREENHOUSE && b == B_FOODSTORE) || (a == B_FOODSTORE && b == B_GREENHOUSE);
}
void Game::RefreshGroups() const {
    if (grpRev == layoutRev && grpN == buildings.size()) return;
    grpRev = layoutRev; grpN = buildings.size();
    size_t n = buildings.size();
    std::vector<int> par(n);
    for (size_t i = 0; i < n; i++) par[i] = (int)i;
    std::function<int(int)> find = [&](int i) { while (par[i] != i) { par[i] = par[par[i]]; i = par[i]; } return i; };
    std::vector<int> fp;
    for (size_t i = 0; i < n; i++) {
        const Building& b = buildings[i];
        if (!b.alive || !StoreType(b.type)) continue;
        Footprint(b.type, b.x, b.y, fp, b.rot);
        for (int t : fp) {
            int nb[6][2];
            Neighbours(t % W(), t / W(), nb);
            for (auto& q : nb) {
                if (!In(q[0], q[1])) continue;
                int o = occ[Idx(q[0], q[1])];
                if (o < 0 || o == (int)i || !buildings[o].alive || !Links(b.type, buildings[o].type)) continue;
                int ra = find((int)i), rb = find(o);
                if (ra != rb) par[std::max(ra, rb)] = std::min(ra, rb);
            }
        }
    }
    grpOf.assign(n, -1);
    grpMem.assign(n, {});
    for (size_t i = 0; i < n; i++) { int r = find((int)i); grpOf[i] = r; }
    // warehouses never mix with others; greenhouses and food storages link with each other
    for (size_t i = 0; i < n; i++) grpMem[grpOf[i]].push_back((int)i);
}
int Game::Leader(int b) const { RefreshGroups(); return b >= 0 && b < (int)grpOf.size() ? grpOf[b] : b; }
const std::vector<int>& Game::Members(int b) const { RefreshGroups(); return grpMem[Leader(b)]; }
bool Game::GroupOpen(int b) const {
    for (int m : Members(b)) if (buildings[m].alive && buildings[m].staffed) return true;
    return false;
}
int Game::GroupWorking(int b) const {
    int k = 0;
    for (int m : Members(b)) if (buildings[m].alive && buildings[m].staffed && buildings[m].type == B_GREENHOUSE) k++;
    return k;
}
int64_t Game::GMat(int b, int e) const {
    int64_t s = 0;
    for (int m : Members(b)) s += e < 0 ? buildings[m].Total() : buildings[m].mat[e];
    return s;
}
int64_t Game::GCap(int b) const {
    int64_t s = 0;
    for (int m : Members(b)) if (buildings[m].type == B_WAREHOUSE) s += buildings[m].Cap();
    return s;
}
int64_t Game::GOrgCap(int b, int e) const {
    int64_t s = 0;
    for (int m : Members(b)) if (buildings[m].type == B_GREENHOUSE) s += e == E_BASIC_ORG ? GH_BASIC_CAP : e == E_COMPLEX_ORG ? GH_COMPLEX_CAP : e == E_NITRATE ? GH_NITRATE_CAP : 0;
    return s;
}
int64_t Game::GFood(int b) const { int64_t s = 0; for (int m : Members(b)) s += buildings[m].food; return s; }
int64_t Game::GParts(int b, int p) const {
    int64_t s = 0;
    for (int m : Members(b)) s += p < 0 ? buildings[m].PartsTotal() : buildings[m].parts[p];
    return s;
}
int64_t Game::GPartCap(int b) const {
    int64_t s = 0;
    for (int m : Members(b)) if (buildings[m].type == B_DEPOT) s += (int64_t)(DEPOT_CAP * buildings[m].Mul());
    return s;
}
int64_t Game::DepotRoomFree(int self) const {
    int64_t room = 0;
    RefreshGroups();
    for (size_t i = 0; i < buildings.size(); i++) {
        const Building& b = buildings[i];
        if (!b.alive || b.type != B_DEPOT || Leader((int)i) != (int)i || !GroupOpen((int)i)) continue;
        room += std::max<int64_t>(0, GPartCap((int)i) - GParts((int)i, -1));
    }
    for (const Unit& o : units)  // loads already heading for a depot
        if (o.alive && o.id != self && o.type == U_TRANSPORT && o.job == JOB_PARTS) room -= o.PartsCargo();
    return room;
}
int64_t Game::GFoodCap(int b) const {
    int64_t s = 0;
    for (int m : Members(b)) if (buildings[m].type == B_GREENHOUSE || buildings[m].type == B_FOODSTORE) s += buildings[m].FoodCap();
    return s;
}
bool Game::GHasStore(int b) const {
    for (int m : Members(b)) if (buildings[m].type == B_FOODSTORE) return true;
    return false;
}
void Game::Gather(int b) {
    for (int m : Members(b)) {
        if (m == b) continue;
        Building& o = buildings[m];
        Building& t = buildings[b];
        for (int e = 0; e < E_COUNT; e++) { t.mat[e] += o.mat[e]; o.mat[e] = 0; }
        for (int p = 0; p < P_COUNT; p++) { t.parts[p] += o.parts[p]; o.parts[p] = 0; }
        t.food += o.food; o.food = 0;
        if (o.type == B_GREENHOUSE && t.type == B_GREENHOUSE) { t.water += o.water; o.water = 0; }
    }
}
// split `total` over members by weight (the last one gets what rounding leaves)
static void Spread(std::vector<int64_t*>& dst, const std::vector<int64_t>& wgt, int64_t total) {
    int64_t ws = 0;
    for (int64_t w : wgt) ws += w;
    if (dst.empty()) return;
    int64_t left = total;
    for (size_t i = 0; i < dst.size(); i++) {
        int64_t v = i + 1 == dst.size() || ws <= 0 ? left : total * wgt[i] / ws;
        *dst[i] = v; left -= v;
    }
}
void Game::Rebalance() {
    RefreshGroups();
    for (size_t l = 0; l < grpMem.size(); l++) {
        const auto& M = grpMem[l];
        if (M.size() < 2) continue;
        std::vector<int64_t*> d;
        std::vector<int64_t> w;
        if (buildings[M[0]].type == B_DEPOT) {
            for (int p = 0; p < P_COUNT; p++) {
                d.clear(); w.clear();
                int64_t tot = 0;
                for (int m : M) { tot += buildings[m].parts[p]; d.push_back(&buildings[m].parts[p]); w.push_back(1); }
                Spread(d, w, tot);
            }
            continue;
        }
        if (buildings[M[0]].type == B_WAREHOUSE) {
            for (int e = 0; e < E_COUNT; e++) {
                d.clear(); w.clear();
                int64_t tot = 0;
                for (int m : M) { tot += buildings[m].mat[e]; d.push_back(&buildings[m].mat[e]); w.push_back(buildings[m].Cap()); }
                Spread(d, w, tot);
            }
            continue;
        }
        // greenhouse group: organics, nitrates and water over the greenhouses, food over everything by its room
        for (int e : {E_BASIC_ORG, E_COMPLEX_ORG, E_NITRATE}) {
            d.clear(); w.clear();
            int64_t tot = 0;
            for (int m : M) { tot += buildings[m].mat[e]; if (buildings[m].type == B_GREENHOUSE) { d.push_back(&buildings[m].mat[e]); w.push_back(1); } else buildings[m].mat[e] = 0; }
            Spread(d, w, tot);
        }
        d.clear(); w.clear();
        int64_t wt = 0;
        for (int m : M) if (buildings[m].type == B_GREENHOUSE) { wt += buildings[m].water; d.push_back(&buildings[m].water); w.push_back(1); }
        Spread(d, w, wt);
        d.clear(); w.clear();
        int64_t ft = 0;
        for (int m : M) { ft += buildings[m].food; d.push_back(&buildings[m].food); w.push_back(buildings[m].FoodCap()); }
        Spread(d, w, ft);
    }
}
int64_t Game::WarehouseRoomFree(int self) const {
    int64_t room = 0;
    RefreshGroups();
    for (size_t i = 0; i < buildings.size(); i++) {
        const Building& b = buildings[i];
        if (!b.alive || b.type != B_WAREHOUSE || Leader((int)i) != (int)i || !GroupOpen((int)i)) continue;
        room += std::max<int64_t>(0, GCap((int)i) - GMat((int)i, -1));
    }
    for (const Unit& o : units)  // loads already heading for a warehouse
        if (o.alive && o.id != self && o.type == U_TRANSPORT && (o.job == JOB_MATERIALS || o.job == JOB_BALANCE) && o.food == 0 && o.Cargo() > 0)
            room -= o.Cargo();
    return room;
}

// ------------------------------------------------------------ cargo rescue
std::string Game::DropCargo(int ui, bool automatic) {
    Unit& u = units[ui];
    if (u.type != U_TRANSPORT) return "Only transports carry cargo";
    if (u.Cargo() <= 0) return "It carries nothing";
    // first, a building next to it that takes it
    int n[6][2];
    Neighbours(u.x, u.y, n);
    for (auto& p : n) {
        if (!In(p[0], p[1]) || u.Cargo() <= 0) continue;
        int bi = occ[Idx(p[0], p[1])];
        if (bi < 0 || !buildings[bi].alive || !GroupOpen(bi)) continue;
        Building& w = buildings[bi];
        if (w.type == B_WAREHOUSE && u.Cargo() - u.food - u.PartsCargo() > 0) {
            Gather(bi);
            int64_t room = GCap(bi) - w.Total();
            if (room > 0) TakeProportional(u.mat, room, w.mat);
        }
        if (w.type == B_DEPOT && u.PartsCargo() > 0) {
            Gather(bi);
            int64_t room = GPartCap(bi) - w.PartsTotal();
            for (int k = 0; k < P_COUNT && room > 0; k++) { int64_t t = std::min(room, u.parts[k]); u.parts[k] -= t; w.parts[k] += t; room -= t; }
        }
        if ((w.type == B_FOODSTORE || w.type == B_QUARTERS || w.type == B_GREENHOUSE) && u.food > 0) {
            if (w.type != B_QUARTERS) Gather(bi);
            int64_t cap = w.type == B_QUARTERS ? w.FoodCap() : GFoodCap(bi);
            int64_t t = std::clamp<int64_t>(cap - w.food, 0, u.food);
            u.food -= t; w.food += t;
        }
    }
    std::string what;
    int64_t dumped = u.Cargo();
    if (dumped > 0) {
        int64_t np = u.PartsCargo();
        for (int e = 0; e < E_COUNT; e++) { trashed[e] += u.mat[e]; u.mat[e] = 0; }
        for (int k = 0; k < P_COUNT; k++) u.parts[k] = 0;
        what = std::to_string(dumped) + (u.food > 0 ? " food" : np > 0 ? " parts" : " units");
        u.food = 0;
    }
    u.path.clear(); u.pathPos = 0; u.bld = -1; u.dest = -1; u.src = -1; u.elem = -1;
    u.state = S_IDLE; u.timer = 1; u.stuckLoadT = 0;
    u.note = dumped > 0 ? (automatic ? "Dumped its load: nowhere to deliver it" : "Load dumped") : "Unloaded";
    if (dumped > 0 && automatic) events.push_back("A transport dumped its load (" + what + "): nowhere to deliver it for 2 minutes.");
    return dumped > 0 ? "Dumped " + what : "Unloaded into the building next to it";
}

// A loaded transport that can't deliver: food goes to whoever needs it; materials wait
bool Game::Reroute(Unit& u) {
    if (u.PartsCargo() > 0) {  // parts only go to a parts depot
        u.job = JOB_PARTS; u.dest = -1;
        std::vector<int> p;
        if (PathFor(u, S_TO_DROP, p)) { Plan(u, S_TO_DROP); return u.state != S_WAITING; }
        return false;
    }
    if (u.food > 0) {
        int best = -1; int64_t bn = 0;
        for (size_t i = 0; i < buildings.size(); i++) {
            const Building& q = buildings[i];
            if (!q.alive || !q.staffed || q.type != B_QUARTERS) continue;
            int64_t need = q.FoodCap() - q.food;
            if (need > bn) { bn = need; best = (int)i; }
        }
        int keepJob = u.job, keepDest = u.dest;
        if (best >= 0) {
            u.job = JOB_QUARTERS; u.dest = best;
            std::vector<int> p;
            if (PathFor(u, S_TO_DROP, p)) { Plan(u, S_TO_DROP); return u.state != S_WAITING; }
        }
        u.job = JOB_FOOD; u.dest = -1;  // or any food storage (or greenhouse group with a store) with room
        std::vector<int> p;
        if (PathFor(u, S_TO_DROP, p)) { Plan(u, S_TO_DROP); return u.state != S_WAITING; }
        u.job = keepJob; u.dest = keepDest;
        return false;
    }
    if (u.mat[E_BASIC_ORG] + u.mat[E_COMPLEX_ORG] + u.mat[E_NITRATE] == u.Cargo()) {  // only greenhouse inputs: a greenhouse
        int keepJob = u.job, keepDest = u.dest;
        u.job = JOB_ORGANICS; u.dest = -1;
        std::vector<int> p;
        if (PathFor(u, S_TO_DROP, p)) { Plan(u, S_TO_DROP); return u.state != S_WAITING; }
        u.job = keepJob; u.dest = keepDest;
    }
    if (u.job != JOB_MATERIALS) {  // any warehouse with room
        int keepJob = u.job, keepDest = u.dest;
        u.job = JOB_MATERIALS; u.dest = -1;
        std::vector<int> p;
        if (PathFor(u, S_TO_DROP, p)) { Plan(u, S_TO_DROP); return u.state != S_WAITING; }
        u.job = keepJob; u.dest = keepDest;
    }
    return false;
}


// Building next to (x,y) that suits this transport's job for a pickup or a drop.
// Linked buildings count as one: their stock and room are the group's.
int Game::AdjacentFor(const Unit& u, int state, int x, int y) const {
    int n[6][2];
    Neighbours(x, y, n);
    int best = -1;
    int64_t bestAmt = -1;
    for (auto& p : n) {
        if (!In(p[0], p[1])) continue;
        int bi = occ[Idx(p[0], p[1])];
        if (bi < 0 || !buildings[bi].alive) continue;
        const Building& b = buildings[bi];
        if (StoreType(b.type) ? !GroupOpen(bi) : !b.staffed) continue;
        int64_t amt = -1;
        if (state == S_TO_PICKUP && u.pickup >= 0 && Leader(bi) != Leader(u.pickup)) continue;  // only its own facility
        if (state == S_TO_PICKUP) {
            if (u.job == JOB_MATERIALS && b.type == B_PROCESSOR && b.Total() > 0) amt = b.Total();
            if (u.job == JOB_ORGANICS && b.type == B_WAREHOUSE) {  // organics, and (with a greenhouse in mind) ones it lacks
                int64_t o = 0;
                for (int e : {E_BASIC_ORG, E_COMPLEX_ORG, E_NITRATE})
                    if (u.dest < 0 || GMat(u.dest, e) < GOrgCap(u.dest, e)) o += GMat(bi, e);
                if (o > 0) amt = o;
            }
            if (u.job == JOB_FOOD && b.type == B_GREENHOUSE && !GHasStore(bi) && GFood(bi) > 0) amt = GFood(bi);
            if (u.job == JOB_QUARTERS && (b.type == B_FOODSTORE || b.type == B_GREENHOUSE) && GFood(bi) > 0)
                amt = GFood(bi) + (b.type == B_FOODSTORE || GHasStore(bi) ? 1000000 : 0);  // food storage first
            if (u.job == JOB_BALANCE && b.type == B_WAREHOUSE && u.src >= 0 && Leader(bi) == Leader(u.src) && GMat(bi, u.elem) > 0) amt = GMat(bi, u.elem);
            if (u.job == JOB_PARTS && IsShop(b.type) && b.PartsTotal() > 0 && (u.src < 0 || bi == u.src)) amt = b.PartsTotal();
        } else {
            if (u.job == JOB_PARTS && b.type == B_DEPOT && GParts(bi, -1) < GPartCap(bi)) amt = GPartCap(bi) - GParts(bi, -1);
            if (u.job == JOB_QUARTERS && b.type == B_QUARTERS && (u.dest >= 0 ? bi == u.dest : b.food < b.FoodCap())) amt = b.FoodCap() - b.food;
            if ((u.job == JOB_MATERIALS || (u.job == JOB_BALANCE && (u.dest < 0 || Leader(bi) == Leader(u.dest)))) && b.type == B_WAREHOUSE &&
                GMat(bi, -1) < GCap(bi) && !(u.job == JOB_BALANCE && u.src >= 0 && Leader(bi) == Leader(u.src)))
                amt = GCap(bi) - GMat(bi, -1);
            if (u.job == JOB_FOOD && (b.type == B_FOODSTORE || (b.type == B_GREENHOUSE && GHasStore(bi))) && GFood(bi) < GFoodCap(bi)) amt = GFoodCap(bi) - GFood(bi);
            if (u.job == JOB_ORGANICS && b.type == B_GREENHOUSE &&
                (u.dest >= 0 ? Leader(bi) == Leader(u.dest) : (GMat(bi, E_BASIC_ORG) < GOrgCap(bi, E_BASIC_ORG) || GMat(bi, E_COMPLEX_ORG) < GOrgCap(bi, E_COMPLEX_ORG) || GMat(bi, E_NITRATE) < GOrgCap(bi, E_NITRATE))))
                amt = GOrgCap(bi, E_BASIC_ORG) + GOrgCap(bi, E_COMPLEX_ORG) + GOrgCap(bi, E_NITRATE) - GMat(bi, E_BASIC_ORG) - GMat(bi, E_COMPLEX_ORG) - GMat(bi, E_NITRATE);
        }
        if (amt > bestAmt) { bestAmt = amt; best = bi; }
    }
    return best;
}

static const int ORG_E[3] = {E_BASIC_ORG, E_COMPLEX_ORG, E_NITRATE};
static const int ORG_GROW[3] = {GROW_BASIC, GROW_COMPLEX, GROW_NITRATE};

int Game::GreenhouseOf(int b) const {
    for (int m : Members(b)) if (buildings[m].alive && buildings[m].type == B_GREENHOUSE) return m;
    return -1;
}

int64_t Game::OrganicsNeed(int gh, const int64_t* avail, int skip, bool* starving) const {
    int64_t def[3];
    for (int k = 0; k < 3; k++) def[k] = GOrgCap(gh, ORG_E[k]) - GMat(gh, ORG_E[k]);
    int64_t pending = 0;  // empty transports on their way to collect for it
    for (const Unit& o : units) {
        if (!o.alive || o.id == skip || o.type != U_TRANSPORT || !o.staffed || o.job != JOB_ORGANICS || o.dest < 0 || Leader(o.dest) != Leader(gh)) continue;
        if (o.Cargo() > 0) { for (int k = 0; k < 3; k++) def[k] -= o.mat[ORG_E[k]]; continue; }  // loaded: on its way
        bool collecting = o.state == S_TO_PICKUP || o.state == S_LOADING || (o.state == S_WAITING && o.retry == S_TO_PICKUP) || o.resume == S_TO_PICKUP;
        if (collecting) pending += o.CargoCap();  // an idle one with an old destination claims nothing
    }
    int64_t need = 0;
    bool starv = false;
    for (int k = 0; k < 3; k++) {
        int64_t d = std::max<int64_t>(0, def[k]);
        if (avail) d = std::min(d, std::max<int64_t>(0, avail[k]));
        need += d;
        if (d > 0 && GMat(gh, ORG_E[k]) < ORG_GROW[k]) starv = true;
    }
    need -= pending;
    if (need <= 0) { need = 0; starv = false; }
    if (starving) *starving = starv;
    return need;
}

static int64_t QuartersNeed(const Game& g, int qi) {
    int64_t need = g.buildings[qi].FoodCap() - g.buildings[qi].food;
    for (const Unit& o : g.units)
        if (o.alive && o.type == U_TRANSPORT && o.job == JOB_QUARTERS && o.dest == qi)
            need -= o.Cargo() > 0 ? o.Cargo() : o.CargoCap();
    return std::max<int64_t>(0, need);
}

const char* Game::GreenhouseStatus(int gh) const {
    const Building& g = buildings[gh];
    int64_t water = 0;
    for (int m : Members(gh)) if (buildings[m].type == B_GREENHOUSE) water += buildings[m].water;
    if (GFood(gh) + g.GrowFood() > GFoodCap(gh)) return GHasStore(gh) ? "Paused: its food storage is full" : "Paused: food is full, waiting for a transport";
    if (water < GROW_WATER) return g.target < 0 ? "Needs water: no pipeline to water tanks" : g.tankFull ? "Needs water: the tanks are empty" : "Waiting for water";
    if (GMat(gh, E_BASIC_ORG) < GROW_BASIC) return "Needs basic organics (from a warehouse)";
    if (GMat(gh, E_COMPLEX_ORG) < GROW_COMPLEX) return "Needs complex organics (from a warehouse)";
    if (GMat(gh, E_NITRATE) < GROW_NITRATE) return "Needs nitrates (from a warehouse)";
    if (Linked(gh)) {  // shared workers: members past the group's workers wait
        int pos = 0;
        for (int m : Members(gh)) { if (m == gh) break; if (buildings[m].type == B_GREENHOUSE) pos++; }
        if (pos >= GroupWorking(gh)) return "Not enough workers in the group";
    }
    return "";
}

void Game::SetTransportMode(int ui, int mode) {
    Unit& u = units[ui];
    u.mode = mode;
    if (u.Cargo() > 0) return;  // finish the current delivery first
    if (u.state == S_TO_PICKUP || u.state == S_LOADING || u.state == S_WAITING || u.state == S_IDLE) {
        u.path.clear(); u.pathPos = 0; u.bld = -1; u.dest = -1;
        u.state = S_IDLE; u.timer = 1; u.note.clear();
    }
}

// Warehouse balancing: a material a warehouse group asks for (its "wanted" setting) that sits
// in another group, or else from the fullest group to the emptiest one. Returns a score (0 = nothing).
static int GroupWant(const Game& g, int b) {
    for (int m : g.Members(b)) if (g.buildings[m].sel1 >= 0) return g.buildings[m].sel1;
    return -1;
}
float Game::BalancePlan(const Unit& u, int& src, int& dst, int& el) const {
    std::vector<int> L;
    for (size_t i = 0; i < buildings.size(); i++)
        if (buildings[i].alive && buildings[i].type == B_WAREHOUSE && Leader((int)i) == (int)i && GroupOpen((int)i)) L.push_back((int)i);
    if (L.size() < 2) return 0;
    auto room = [&](int b) {  // minus loads already heading there
        int64_t r = GCap(b) - GMat(b, -1);
        for (const Unit& o : units)
            if (o.alive && o.id != u.id && o.type == U_TRANSPORT && o.job == JOB_BALANCE && o.dest >= 0 && Leader(o.dest) == b)
                r -= o.Cargo() > 0 ? o.Cargo() : o.CargoCap();
        return r;
    };
    int64_t bestAmt = 0;
    for (int B : L) {
        int e = GroupWant(*this, B);
        if (e < 0) continue;
        int64_t rB = room(B);
        if (rB < 500) continue;
        for (int A : L) {
            if (A == B || GroupWant(*this, A) == e) continue;
            int64_t amt = std::min(GMat(A, e), rB);
            if (amt > bestAmt) { bestAmt = amt; src = A; dst = B; el = e; }
        }
    }
    if (bestAmt >= 500) return 0.6f;
    float hi = -1, lo = 2;
    int A = -1, B = -1;
    for (int b : L) {
        float f = (float)GMat(b, -1) / std::max<int64_t>(1, GCap(b));
        if (f > hi) { hi = f; A = b; }
        if (f < lo && room(b) >= 1000) { lo = f; B = b; }
    }
    if (A < 0 || B < 0 || A == B || hi - lo < 0.25f) return 0;
    src = A; dst = B; el = -1;
    return 0.3f * (hi - lo);
}

// Pick the most needed job (or the player's choice) and head to its pickup.
bool Game::StartJob(Unit& u) {
    struct Cand { int job; float score; int dest; int src = -1, elem = -1; };
    std::vector<Cand> c;
    bool whOrg = false, foodAny = false;
    int64_t orgHave[3] = {0, 0, 0};  // organics in the open warehouses
    int64_t foodRoomFree = 0;
    for (size_t i = 0; i < buildings.size(); i++) {
        const Building& b = buildings[i];
        if (!b.alive || !StoreType(b.type) || Leader((int)i) != (int)i || !GroupOpen((int)i)) continue;
        if ((b.type == B_FOODSTORE || b.type == B_GREENHOUSE) && GFood((int)i) > 0) foodAny = true;
        if (b.type == B_WAREHOUSE) for (int k = 0; k < 3; k++) orgHave[k] += GMat((int)i, ORG_E[k]);
        if (b.type == B_FOODSTORE || (b.type == B_GREENHOUSE && GHasStore((int)i))) foodRoomFree += std::max<int64_t>(0, GFoodCap((int)i) - GFood((int)i));
    }
    whOrg = orgHave[0] + orgHave[1] + orgHave[2] > 0;
    for (const Unit& o : units)  // food already on its way to storage
        if (o.alive && o.id != u.id && o.type == U_TRANSPORT && o.job == JOB_FOOD) foodRoomFree -= o.food;
    bool whRoom = WarehouseRoomFree(u.id) > 0, foodRoom = foodRoomFree > 0;
    u.src = -1; u.elem = -1;
    if (u.pickup >= 0 && (u.pickup >= (int)buildings.size() || !buildings[u.pickup].alive)) u.pickup = -1;
    if (u.pickup >= 0) {  // the player chose where it collects: the job follows from that facility
        const Building& p = buildings[u.pickup];
        int job = PickupJob(p.type), dest = -1;
        const char* why = "";
        auto bestHome = [&]() {
            int best = -1; int64_t bn = 0;
            for (size_t i = 0; i < buildings.size(); i++) {
                const Building& q = buildings[i];
                if (!q.alive || !q.staffed || q.type != B_QUARTERS) continue;
                int64_t n = QuartersNeed(*this, (int)i);
                if (n > bn) { bn = n; best = (int)i; }
            }
            return best;
        };
        if (!GroupOpen(u.pickup)) why = !p.crew ? (p.staffOn ? "Its pickup facility has no workers" : "Its pickup facility has staffing switched off")
                                      : !p.powerOn ? "Its pickup facility is switched off from the grid" : "Its pickup facility has no power";
        else if (job == JOB_MATERIALS) { if (p.Total() <= 0) why = "Waiting: nothing to pick up yet"; else if (!whRoom) why = "No warehouse with room"; }
        else if (job == JOB_PARTS) { if (p.PartsTotal() <= 0) why = "Waiting: no parts made yet"; else if (DepotRoomFree(u.id) <= 0) why = "No parts depot with room"; }
        else if (job == JOB_ORGANICS) {
            int64_t have[3] = {GMat(u.pickup, E_BASIC_ORG), GMat(u.pickup, E_COMPLEX_ORG), GMat(u.pickup, E_NITRATE)};
            if (have[0] + have[1] + have[2] <= 0) why = "Waiting: this warehouse has no organics or nitrates";
            else {  // the greenhouse groups that need what this warehouse has, neediest first; the first one it can reach
                std::vector<std::pair<float, int>> gh;
                for (size_t i = 0; i < buildings.size(); i++) {
                    if (!buildings[i].alive || !StoreType(buildings[i].type) || Leader((int)i) != (int)i || GroupWorking((int)i) <= 0) continue;
                    int g = GreenhouseOf((int)i);
                    if (g < 0) continue;
                    bool starving = false;
                    int64_t need = OrganicsNeed(g, have, u.id, &starving);
                    if (need > 0) gh.push_back({(float)need / (GOrgCap(g, E_BASIC_ORG) + GOrgCap(g, E_COMPLEX_ORG) + GOrgCap(g, E_NITRATE)) + (starving ? 1.0f : 0.0f), g});
                }
                std::sort(gh.begin(), gh.end(), [](const auto& l, const auto& r) { return l.first > r.first; });
                for (auto& k : gh) {
                    Unit probe = u;
                    probe.job = JOB_ORGANICS; probe.dest = k.second;
                    std::vector<int> pth;
                    if (PathFor(probe, S_TO_DROP, pth)) { dest = k.second; break; }
                }
                if (gh.empty()) why = "No greenhouse needs the organics this warehouse has";
                else if (dest < 0) why = "Can't reach a greenhouse that needs organics by road";
            }
        } else if (job == JOB_FOOD) {
            if (GFood(u.pickup) <= 0) why = "Waiting: no food grown yet";
            else if (GHasStore(u.pickup)) { job = JOB_QUARTERS; dest = bestHome(); if (dest < 0) why = "No living quarters needs food"; }
            else if (!foodRoom) { job = JOB_QUARTERS; dest = bestHome(); if (dest < 0) why = "No food storage with room, and no quarters needs food"; }
        } else if (job == JOB_QUARTERS) {
            dest = bestHome();
            if (GFood(u.pickup) <= 0) why = "Waiting: this food storage is empty";
            else if (dest < 0) why = "No living quarters needs food";
        }
        if (!*why) {
            u.job = job;
            u.dest = dest;
            std::vector<int> pth;
            if (PathFor(u, S_TO_PICKUP, pth)) {
                u.state = S_TO_PICKUP;
                u.note.clear();
                u.path = std::move(pth);
                u.pathPos = 0;
                u.stepT = 0;
                if (u.path.empty()) Arrived(u);
                return true;
            }
            why = "Can't reach its pickup facility by road";
        }
        u.dest = -1;
        u.note = why;
        return false;
    }
    float mat = -1, food = -1, home = -1, parts = -1;
    int homeDest = -1, partsSrc = -1;
    std::vector<std::pair<float, int>> orgs;  // greenhouse groups that need organics: score, a greenhouse of the group
    // what other transports are already on their way to collect (so two don't queue for one load)
    int64_t matHave = 0, foodHave = 0, matClaim = 0, foodClaim = 0, partsHave = 0, partsClaim = 0;
    for (const Building& b : buildings) {
        if (!b.alive || !b.staffed) continue;
        if (IsShop(b.type)) partsHave += b.PartsTotal();
        if (b.type == B_PROCESSOR) matHave += b.Total();
        if (b.type == B_GREENHOUSE && !GHasStore((int)(&b - &buildings[0]))) foodHave += b.food;
    }
    for (const Unit& o : units) {
        if (!o.alive || o.id == u.id || o.type != U_TRANSPORT || (o.state != S_TO_PICKUP && o.state != S_LOADING)) continue;
        if (o.job == JOB_MATERIALS) matClaim += o.CargoCap() - o.Cargo();
        if (o.job == JOB_FOOD) foodClaim += o.CargoCap() - o.Cargo();
        if (o.job == JOB_PARTS) partsClaim += o.PartsCap() - o.PartsCargo();
    }
    bool partsFree = partsHave - partsClaim >= (u.mode == JOB_PARTS ? 1 : PARTS_PICKUP), depotRoom = DepotRoomFree(u.id) > 0;
    bool matFree = matHave - matClaim >= (u.mode == JOB_MATERIALS ? 1 : ORE_TO_MAT);
    bool foodFree = foodHave - foodClaim >= (u.mode == JOB_FOOD ? 1 : GH_FOOD_PICKUP / 2);
    for (size_t i = 0; i < buildings.size(); i++) {
        const Building& b = buildings[i];
        if (!b.alive || (StoreType(b.type) ? (Leader((int)i) != (int)i || !GroupOpen((int)i)) : !b.staffed)) continue;
        if (b.type == B_QUARTERS && foodAny) {
            int64_t need = QuartersNeed(*this, (int)i);
            if (need >= Q_ORDER_MIN || (need > 0 && u.mode == JOB_QUARTERS)) {
                float sc = (float)need / b.FoodCap();
                if (b.food < b.residents * EAT_RATE * 180) sc += 1.0f;  // under 3 minutes left: urgent
                if (sc > home) { home = sc; homeDest = (int)i; }
            }
        }
        if (b.type == B_PROCESSOR && b.Total() > 0 && whRoom && matFree) mat = std::max(mat, (float)b.Total() / b.Cap());
        if (IsShop(b.type) && depotRoom && partsFree && (b.PartsTotal() >= PARTS_PICKUP || (u.mode == JOB_PARTS && b.PartsTotal() > 0))) {
            int64_t claimed = 0;  // what transports already on their way there will take
            for (const Unit& o : units)
                if (o.alive && o.id != u.id && o.type == U_TRANSPORT && o.job == JOB_PARTS && o.src == (int)i && (o.state == S_TO_PICKUP || o.state == S_LOADING)) claimed += o.PartsCap();
            if (b.PartsTotal() - claimed < (u.mode == JOB_PARTS ? 1 : PARTS_PICKUP)) continue;
            float sc = (float)b.PartsTotal() / SHOP_PART_CAP + (b.PartsTotal() >= SHOP_PART_CAP ? 0.3f : 0.0f);
            if (sc > parts) { parts = sc; partsSrc = (int)i; }
        }
        if (b.type == B_GREENHOUSE && !GHasStore((int)i) && foodRoom && foodFree && (GFood((int)i) >= GH_FOOD_PICKUP || (u.mode == JOB_FOOD && GFood((int)i) > 0)))
            food = std::max(food, (float)GFood((int)i) / GFoodCap((int)i));
        // a greenhouse group, whatever building leads it (a food storage linked to it can): organics it lacks
        if (whOrg && StoreType(b.type) && GroupWorking((int)i) > 0) {
            int g = GreenhouseOf((int)i);
            if (g < 0) continue;
            bool starving = false;
            int64_t need = OrganicsNeed(g, orgHave, u.id, &starving);  // only what the warehouses can supply
            if (need <= 0 || (need < GH_ORDER_MIN && !starving && u.mode != JOB_ORGANICS)) continue;
            float sc = (float)need / (GOrgCap(g, E_BASIC_ORG) + GOrgCap(g, E_COMPLEX_ORG) + GOrgCap(g, E_NITRATE));
            if (starving) sc += 0.5f;
            orgs.push_back({sc, g});
        }
    }
    if (mat >= 0) c.push_back({JOB_MATERIALS, mat, -1});
    for (auto& k : orgs) c.push_back({JOB_ORGANICS, k.first, k.second});
    if (food >= 0) c.push_back({JOB_FOOD, food, -1});
    if (home >= 0) c.push_back({JOB_QUARTERS, home, homeDest});
    if (parts >= 0) c.push_back({JOB_PARTS, parts, -1, partsSrc});
    if (u.mode == JOB_BALANCE || (u.mode == MODE_AUTO && c.empty())) {  // even out the warehouses
        int src = -1, dst = -1, el = -1;
        float sc = BalancePlan(u, src, dst, el);
        if (sc > 0) c.push_back({JOB_BALANCE, sc, dst, src, el});
    }
    if (u.mode != MODE_AUTO) c.erase(std::remove_if(c.begin(), c.end(), [&](const Cand& k) { return k.job != u.mode; }), c.end());
    std::sort(c.begin(), c.end(), [](const Cand& l, const Cand& r) { return l.score > r.score; });
    for (const Cand& k : c) {
        u.job = k.job;
        u.dest = k.dest;
        u.src = k.src; u.elem = k.elem;
        std::vector<int> p;
        if (!PathFor(u, S_TO_PICKUP, p)) continue;
        if (k.job == JOB_ORGANICS) {  // and it must reach that greenhouse too, or the next one gets its turn
            std::vector<int> q;
            if (!PathFor(u, S_TO_DROP, q)) continue;
        }
        u.state = S_TO_PICKUP;
        u.note.clear();
        u.path = std::move(p);
        u.pathPos = 0;
        u.stepT = 0;
        if (u.path.empty()) Arrived(u);
        return true;
    }
    u.dest = -1; u.src = -1; u.elem = -1;
    if (!c.empty()) u.note = "Can't reach any job by road";
    else if (u.mode == JOB_ORGANICS) u.note = !whOrg ? "No open warehouse has organics or nitrates" : "No greenhouse needs the organics the warehouses have";
    else if (u.mode == JOB_FOOD) u.note = "No greenhouse food to move, or no food storage with room";
    else if (u.mode == JOB_MATERIALS) u.note = "No processor materials to move, or no warehouse with room";
    else if (u.mode == JOB_QUARTERS) u.note = "No living quarters needs food, or there is no food to bring";
    else if (u.mode == JOB_BALANCE) u.note = "The warehouses are balanced (and no wanted material is elsewhere)";
    else if (u.mode == JOB_PARTS) u.note = "No machine shop has parts to move, or no parts depot has room";
    else u.note = c.empty() ? "Nothing to move" : "Can't reach any job by road";
    return false;
}

void Game::UpdateTransport(Unit& u, float dt) {
    switch (u.state) {
        case S_IDLE:
            u.timer += dt;
            if (u.timer >= 1.0f) {
                u.timer = u.Cargo() > 0 ? 0.0f : -1.0f;  // look for work every 2 s
                if (u.Cargo() > 0) Plan(u, S_TO_DROP);
                else StartJob(u);
            }
            break;
        case S_LOADING: {
            if (u.bld < 0 || !buildings[u.bld].alive || !AdjacentToBuilding(u.bld, u.x, u.y)) { u.state = S_IDLE; break; }
            Building& p = buildings[u.bld];
            if (StoreType(p.type)) Gather(u.bld);
            u.timer += dt;
            if (u.job == JOB_BALANCE) {
                if (u.dest < 0 || !buildings[u.dest].alive || u.src < 0) { u.dest = u.src = -1; u.state = S_IDLE; break; }
                int64_t room = GCap(u.dest) - GMat(u.dest, -1);
                for (const Unit& o : units)
                    if (o.alive && o.id != u.id && o.job == JOB_BALANCE && o.dest >= 0 && Leader(o.dest) == Leader(u.dest)) room -= o.Cargo();
                int64_t t = std::min(room, u.CargoCap() - u.Cargo());
                if (u.elem >= 0) t = std::min(t, p.mat[u.elem]);
                else {  // a mix, keeping the far group's share in proportion (so it stays even)
                    float fA = (float)p.Total() / std::max<int64_t>(1, GCap(u.bld)), fB = (float)GMat(u.dest, -1) / std::max<int64_t>(1, GCap(u.dest));
                    int64_t even = (int64_t)((fA - fB) * GCap(u.bld) * GCap(u.dest) / (double)std::max<int64_t>(1, GCap(u.bld) + GCap(u.dest)));
                    t = std::min(t, even);
                }
                if (t <= 0) { u.note = "Nothing left to move"; u.dest = u.src = -1; u.state = S_IDLE; break; }
                std::vector<int> path;
                if (!PathFor(u, S_TO_DROP, path)) { u.note = "Can't reach the other warehouse by road"; u.dest = u.src = -1; u.state = S_IDLE; break; }
                if (u.elem >= 0) { p.mat[u.elem] -= t; u.mat[u.elem] += t; }
                else TakeProportional(p.mat, t, u.mat);
            } else if (u.job == JOB_PARTS) {
                int64_t have = p.PartsTotal();
                if (have <= 0) { u.state = S_IDLE; break; }
                bool ready = have >= u.PartsCap() || have >= PARTS_PICKUP || u.timer >= TRANSPORT_PATIENCE || u.pressT >= 4;
                if (!ready) { u.note = "Waiting for parts (" + std::to_string(have) + " / " + std::to_string(PARTS_PICKUP) + ")"; break; }
                std::vector<int> path;
                Unit probe = u;
                if (!PathFor(probe, S_TO_DROP, path)) { u.note = "No parts depot with room on its road network"; break; }
                int64_t room = u.PartsCap() - u.PartsCargo();
                for (int k = 0; k < P_COUNT && room > 0; k++) { int64_t t = std::min(room, p.parts[k]); p.parts[k] -= t; u.parts[k] += t; room -= t; }
            } else if (u.job == JOB_MATERIALS) {
                int64_t have = p.Total();
                if (have <= 0) { u.state = S_IDLE; break; }
                bool ready = have >= u.CargoCap() || have > p.Cap() - ORE_TO_MAT ||
                             (p.queue.empty() && p.idleTime >= TRANSPORT_PATIENCE) ||
                             u.pressT >= 4;  // others are stuck behind it: leave with what there is
                if (!ready) { u.note = "Waiting for a full load (" + std::to_string(have) + " / " + std::to_string(u.CargoCap()) + ")"; break; }
                std::vector<int> path;
                Unit probe = u;
                if (!PathFor(probe, S_TO_DROP, path)) { u.note = "No warehouse with room on its road network"; break; }
                TakeProportional(p.mat, u.CargoCap() - u.Cargo(), u.mat);
            } else if (u.job == JOB_ORGANICS) {
                if (u.dest < 0 || !buildings[u.dest].alive) { u.dest = -1; u.state = S_IDLE; break; }
                const Building& g = buildings[u.dest];
                (void)g;
                int64_t needB = GOrgCap(u.dest, E_BASIC_ORG) - GMat(u.dest, E_BASIC_ORG), needC = GOrgCap(u.dest, E_COMPLEX_ORG) - GMat(u.dest, E_COMPLEX_ORG);
                int64_t needN = GOrgCap(u.dest, E_NITRATE) - GMat(u.dest, E_NITRATE);
                for (const Unit& o : units)  // minus what other transports are already bringing
                    if (o.alive && o.id != u.id && o.job == JOB_ORGANICS && o.dest >= 0 && Leader(o.dest) == Leader(u.dest)) { needB -= o.mat[E_BASIC_ORG]; needC -= o.mat[E_COMPLEX_ORG]; needN -= o.mat[E_NITRATE]; }
                // the scarce inputs first: complex organics, then nitrates, then basic organics
                int64_t tC = std::clamp<int64_t>(std::min(needC, p.mat[E_COMPLEX_ORG]), 0, u.CargoCap());
                int64_t tN = std::clamp<int64_t>(std::min(needN, p.mat[E_NITRATE]), 0, u.CargoCap() - tC);
                int64_t tB = std::clamp<int64_t>(std::min(needB, p.mat[E_BASIC_ORG]), 0, u.CargoCap() - tC - tN);
                if (tB + tC + tN <= 0) { u.note = "This warehouse has none of the organics the greenhouse needs"; u.dest = -1; u.state = S_IDLE; break; }
                std::vector<int> path;
                if (!PathFor(u, S_TO_DROP, path)) { u.note = "Can't reach the greenhouse by road"; u.dest = -1; u.state = S_IDLE; break; }
                p.mat[E_BASIC_ORG] -= tB; u.mat[E_BASIC_ORG] += tB;
                p.mat[E_COMPLEX_ORG] -= tC; u.mat[E_COMPLEX_ORG] += tC;
                p.mat[E_NITRATE] -= tN; u.mat[E_NITRATE] += tN;
            } else if (u.job == JOB_QUARTERS) {
                if (u.dest < 0 || !buildings[u.dest].alive) { u.dest = -1; u.state = S_IDLE; break; }
                int64_t need = buildings[u.dest].FoodCap() - buildings[u.dest].food;
                for (const Unit& o : units)
                    if (o.alive && o.id != u.id && o.job == JOB_QUARTERS && o.dest == u.dest) need -= o.food;
                int64_t t = std::clamp<int64_t>(std::min(need, p.food), 0, u.CargoCap());
                if (t <= 0) { u.dest = -1; u.state = S_IDLE; break; }
                std::vector<int> path;
                if (!PathFor(u, S_TO_DROP, path)) { u.note = "Can't reach the living quarters by road"; u.dest = -1; u.state = S_IDLE; break; }
                p.food -= t; u.food += t;
            } else {
                if (p.food <= 0) { u.state = S_IDLE; break; }
                bool ready = p.food >= GH_FOOD_PICKUP || u.timer >= TRANSPORT_PATIENCE || u.pressT >= 4;
                if (!ready) { u.note = "Waiting for a full load (" + std::to_string(p.food) + " / " + std::to_string(u.CargoCap()) + " food)"; break; }
                std::vector<int> path;
                if (!PathFor(u, S_TO_DROP, path)) { u.note = "No food storage with room on its road network"; break; }
                int64_t t = std::min<int64_t>(p.food, u.CargoCap());
                p.food -= t; u.food += t;
            }
            std::vector<int> path;
            PathFor(u, S_TO_DROP, path);
            u.note.clear();
            u.state = S_TO_DROP;
            u.bld = -1;
            u.path = std::move(path);
            u.pathPos = 0;
            u.stepT = 0;
            if (u.path.empty()) Arrived(u);
            break;
        }
        case S_DROPPING: {
            if (u.bld < 0 || !buildings[u.bld].alive || !AdjacentToBuilding(u.bld, u.x, u.y)) { Plan(u, S_TO_DROP); break; }
            Building& w = buildings[u.bld];
            if (StoreType(w.type)) Gather(u.bld);
            if (u.job == JOB_PARTS) {
                int64_t room = std::max<int64_t>(0, GPartCap(u.bld) - w.PartsTotal());
                for (int k = 0; k < P_COUNT && room > 0; k++) { int64_t t = std::min(room, u.parts[k]); u.parts[k] -= t; w.parts[k] += t; room -= t; }
            } else if (u.job == JOB_MATERIALS || u.job == JOB_BALANCE) {
                TakeProportional(u.mat, std::max<int64_t>(0, GCap(u.bld) - w.Total()), w.mat);
                if (u.job == JOB_BALANCE) { u.dest = u.src = -1; u.elem = -1; if (u.Cargo() > 0) { u.job = JOB_MATERIALS; Plan(u, S_TO_DROP); break; } }
            } else if (u.job == JOB_FOOD) {
                int64_t t = std::clamp<int64_t>(GFoodCap(u.bld) - w.food, 0, u.food);
                u.food -= t; w.food += t;
            } else if (u.job == JOB_QUARTERS) {
                int64_t t = std::min<int64_t>(u.food, std::max<int64_t>(0, w.FoodCap() - w.food));
                u.food -= t; w.food += t;
                u.dest = -1;
                if (u.food > 0) { u.job = JOB_FOOD; Plan(u, S_TO_DROP); break; }  // leftovers go to food storage
            } else {
                int64_t tB = std::min<int64_t>(u.mat[E_BASIC_ORG], std::max<int64_t>(0, GOrgCap(u.bld, E_BASIC_ORG) - w.mat[E_BASIC_ORG]));
                int64_t tC = std::min<int64_t>(u.mat[E_COMPLEX_ORG], std::max<int64_t>(0, GOrgCap(u.bld, E_COMPLEX_ORG) - w.mat[E_COMPLEX_ORG]));
                u.mat[E_BASIC_ORG] -= tB; w.mat[E_BASIC_ORG] += tB;
                u.mat[E_COMPLEX_ORG] -= tC; w.mat[E_COMPLEX_ORG] += tC;
                int64_t tN = std::min<int64_t>(u.mat[E_NITRATE], std::max<int64_t>(0, GOrgCap(u.bld, E_NITRATE) - w.mat[E_NITRATE]));
                u.mat[E_NITRATE] -= tN; w.mat[E_NITRATE] += tN;
                u.dest = -1;
                if (u.Cargo() > 0) { u.job = JOB_MATERIALS; Plan(u, S_TO_DROP); break; }  // leftovers go back to a warehouse
            }
            if (u.Cargo() == 0) { u.state = S_IDLE; u.timer = 1; u.note.clear(); u.dest = -1; u.stuckLoadT = 0; }
            else Plan(u, S_TO_DROP);  // this one is full: try another
            break;
        }
    }
}

// ------------------------------------------------------------------ water
// All surface water tiles connected to the pump at the pump's water level.
void Game::WaterBody(int bi, std::vector<int>& tiles) const {
    tiles.clear();
    const Building& b = buildings[bi];
    std::vector<int> fp;
    Footprint(b.type, b.x, b.y, fp, b.rot);
    int lvl = Level(fp[0] % W(), fp[0] / W());
    std::vector<uint8_t> seen((size_t)W() * H(), 0);
    std::vector<int> stack;
    for (int i : fp) if (TopMat(i % W(), i / W()) == M_WATER && Level(i % W(), i / W()) == lvl) { stack.push_back(i); seen[i] = 1; }
    while (!stack.empty()) {
        int c = stack.back();
        stack.pop_back();
        tiles.push_back(c);
        int n[6][2];
        Neighbours(c % W(), c / W(), n);
        for (auto& p : n) {
            if (!In(p[0], p[1])) continue;
            int ni = Idx(p[0], p[1]);
            if (seen[ni] || TopMat(p[0], p[1]) != M_WATER || Level(p[0], p[1]) != lvl) continue;
            seen[ni] = 1;
            stack.push_back(ni);
        }
    }
}

int64_t Game::BodyTopUnits(const Building& b) const {
    int64_t s = 0;
    for (int i : b.body) {
        int x = i % W(), y = i / W();
        if (TopMat(x, y) == M_WATER && Level(x, y) == b.bodyLevel) s += map->At(x, y, Level(x, y) - 1).units;
    }
    return s;
}

// Take one unit of water from the pump's water body (evenly, round robin).
// Returns false when the top layer is used up: the level drops and the pump is destroyed.
bool Game::DrawWater(Building& b) {
    int bi = (int)(&b - &buildings[0]);
    if (b.bodyRev != map->revision || b.body.empty()) {
        WaterBody(bi, b.body);
        b.bodyRev = map->revision;
        b.bodyLevel = b.body.empty() ? -1 : Level(b.body[0] % W(), b.body[0] / W());
        if (b.rr >= b.body.size()) b.rr = 0;
    }
    size_t n = b.body.size();
    for (size_t k = 0; k < n; k++) {
        size_t j = (b.rr + k) % n;
        int x = b.body[j] % W(), y = b.body[j] / W();
        if (TopMat(x, y) != M_WATER || Level(x, y) != b.bodyLevel) continue;
        Voxel& v = map->At(x, y, Level(x, y) - 1);
        if (v.units > 0) { v.units--; b.rr = (j + 1) % n; return true; }
    }
    // top layer used up: the whole body drops one level
    std::vector<int> body = b.body;
    int lvl = b.bodyLevel;
    for (int i : body) {
        int x = i % W(), y = i / W();
        if (TopMat(x, y) == M_WATER && Level(x, y) == lvl) {
            map->At(x, y, lvl - 1) = Voxel();
            map->RecomputeTop(x, y);
        }
    }
    map->revision++;
    std::vector<uint8_t> inBody((size_t)W() * H(), 0);
    for (int i : body) inBody[i] = 1;
    for (size_t k = 0; k < buildings.size(); k++) {
        Building& o = buildings[k];
        if (!o.alive || !DrawsWater(o.type)) continue;
        std::vector<int> fp;
        Footprint(o.type, o.x, o.y, fp, o.rot);
        bool hit = false;
        for (int i : fp) if (inBody[i]) hit = true;
        if (hit) {
            DestroyBuilding((int)k, false);
            events.push_back(o.type == B_INTAKE ? "The water dropped by one tile: a water intake was destroyed. Rebuild it to keep pumping."
                                                : "The water dropped by one tile: a water pump was destroyed. Rebuild it to keep pumping.");
        }
    }
    return false;
}

// An ice boiler melts the ice of its own 3 tiles only, in turn. When one of them runs out,
// that tile disappears and the boiler is destroyed. Returns false then.
bool Game::DrawIce(Building& b) {
    std::vector<int> fp;
    Footprint(b.type, b.x, b.y, fp, b.rot);
    for (size_t k = 0; k < fp.size(); k++) {
        size_t j = (b.rr + k) % fp.size();
        int x = fp[j] % W(), y = fp[j] / W();
        if (TopMat(x, y) != M_ICE || Level(x, y) != b.groundLevel) continue;
        Voxel& v = map->At(x, y, Level(x, y) - 1);
        if (v.units == 0) continue;  // this one is used up: the others go on
        v.units--;
        b.rr = (j + 1) % fp.size();
        return true;
    }
    // all 3 used up: the tiles melt away and take the boiler with them
    DestroyBuilding((int)(&b - &buildings[0]), false);
    events.push_back(b.type == B_ICEDRILL ? "An ice drill used up the ice of its tile and was destroyed. Build a new one on fresh ice."
                                          : "An ice boiler used up the ice of its 3 tiles and was destroyed. Build a new one on fresh ice.");
    return false;
}

// Which tank each pump feeds, and through how many pipeline tiles.
void Game::UpdateNetwork() {
    netDirty = false;
    const int N = W() * H();
    std::vector<int> dist(N, -1);
    std::vector<int> q;
    for (size_t bi = 0; bi < buildings.size(); bi++) {
        Building& b = buildings[bi];
        if (!b.alive || (!IsWaterSource(b.type) && b.type != B_GREENHOUSE && b.type != B_QUARTERS &&
                         b.type != B_FISSION && b.type != B_FUSION && b.type != B_LAUNCHER)) continue;
        bool pump = IsWaterSource(b.type);  // a pump wants a tank with room, a greenhouse one with water
        std::fill(dist.begin(), dist.end(), -1);
        q.clear();
        std::vector<int> fp;
        Footprint(b.type, b.x, b.y, fp, b.rot);
        for (int i : fp) {
            int n[6][2];
            Neighbours(i % W(), i / W(), n);
            for (auto& p : n)
                if (In(p[0], p[1]) && pipe[Idx(p[0], p[1])] && dist[Idx(p[0], p[1])] < 0) { dist[Idx(p[0], p[1])] = 1; q.push_back(Idx(p[0], p[1])); }
        }
        int best = -1, bestD = 0, anyTank = -1, anyD = 0;
        for (size_t h = 0; h < q.size(); h++) {
            int c = q[h];
            int n[6][2];
            Neighbours(c % W(), c / W(), n);
            for (auto& p : n) {
                if (!In(p[0], p[1])) continue;
                int ni = Idx(p[0], p[1]);
                int t = occ[ni];
                if (t >= 0 && buildings[t].type == B_TANK && buildings[t].alive && buildings[t].staffed) {
                    if (anyTank < 0) { anyTank = t; anyD = dist[c]; }
                    if (best < 0 && (pump ? buildings[t].water < buildings[t].WaterCap() : buildings[t].water > 0)) { best = t; bestD = dist[c]; }
                }
                if (pipe[ni] && dist[ni] < 0) { dist[ni] = dist[c] + 1; q.push_back(ni); }
            }
        }
        b.tankFull = best < 0 && anyTank >= 0;
        b.target = best >= 0 ? best : anyTank;
        b.pipeLen = best >= 0 ? bestD : anyD;
    }
    // universities: the researchers commute from living quarters by road (or next door)
    std::vector<uint8_t> seen;
    for (size_t bi = 0; bi < buildings.size(); bi++) {
        Building& b = buildings[bi];
        if (!b.alive || b.type != B_UNIVERSITY) continue;
        b.target = -1;
        seen.assign((size_t)N, 0);
        q.clear();
        std::vector<int> fp;
        Footprint(b.type, b.x, b.y, fp, b.rot);
        auto homeAt = [&](int x, int y) {
            int o = occ[Idx(x, y)];
            return o >= 0 && buildings[o].alive && buildings[o].type == B_QUARTERS ? o : -1;
        };
        for (int i : fp) {
            int n[6][2];
            Neighbours(i % W(), i / W(), n);
            for (auto& p : n) {
                if (!In(p[0], p[1])) continue;
                int ni = Idx(p[0], p[1]);
                if (b.target < 0 && homeAt(p[0], p[1]) >= 0) b.target = homeAt(p[0], p[1]);
                if (road[ni] && !seen[ni]) { seen[ni] = 1; q.push_back(ni); }
            }
        }
        for (size_t h = 0; h < q.size() && b.target < 0; h++) {
            int n[6][2];
            Neighbours(q[h] % W(), q[h] / W(), n);
            for (auto& p : n) {
                if (!In(p[0], p[1])) continue;
                int ni = Idx(p[0], p[1]);
                if (homeAt(p[0], p[1]) >= 0) { b.target = homeAt(p[0], p[1]); break; }
                if (road[ni] && !seen[ni]) { seen[ni] = 1; q.push_back(ni); }
            }
        }
    }
}

void Game::Update(float dt) {
    AssignWorkers();
    if (setup) return;  // nothing happens until the first living quarters is placed
    time += dt;
    UpdateSites(dt);
    UpdatePower(dt);
    for (Building& b : buildings) if (b.alive && b.type == B_CONVERTER) UpdateConverter(b, dt);
    for (size_t i = 0; i < buildings.size(); i++) {  // (a new vehicle may be added: no references kept)
        if (!buildings[i].alive) continue;
        if (IsShop(buildings[i].type)) UpdateShop(buildings[i], dt);
        else if (buildings[i].type == B_ASSEMBLY) UpdateAssembly(buildings[i], dt);
    }
    {   // victory points for each new hundred people
        int h = Population() / 100;
        while (popHundreds < h) {
            popHundreds++;
            AddVP(VP_PER_100_PEOPLE, "The colony reached " + std::to_string(popHundreds * 100) + " people: +" + std::to_string(VP_PER_100_PEOPLE) + " victory points.");
        }
    }
    static float netTimer = 0;
    netTimer += dt;
    if (netDirty || netTimer > 1.0f) { netTimer = 0; UpdateNetwork(); }
    for (size_t bi = 0; bi < buildings.size(); bi++) {
        Building& b = buildings[bi];
        if (!b.alive || !IsWaterSource(b.type) || !b.staffed) continue;
        Building* tank = b.target >= 0 && buildings[b.target].alive ? &buildings[b.target] : nullptr;
        // water in the pipe moves on; it is delivered when it reaches a tank with room
        for (float& t : b.transit) t -= dt * PIPE_SPEED;
        while (!b.transit.empty() && b.transit.front() <= 0 && tank && tank->water < tank->WaterCap()) { tank->water++; b.transit.pop_front(); }
        if (!tank || tank->water + (int64_t)b.transit.size() >= tank->WaterCap()) { b.accum = 0; continue; }
        b.accum += dt * b.PumpRate();
        while (b.accum >= 1 && b.alive) {
            b.accum -= 1;
            if (!(MeltsIce(b.type) ? DrawIce(b) : DrawWater(b))) break;  // this pump or boiler is gone
            b.transit.push_back((float)std::max(1, b.pipeLen));
        }
    }
    for (Building& b : buildings) {
        if (!b.alive || (b.type != B_GREENHOUSE && b.type != B_QUARTERS && b.type != B_FISSION && b.type != B_FUSION && b.type != B_LAUNCHER)) continue;
        // water arrives through the pipeline from a tank
        for (float& t : b.transit) t -= dt * PIPE_SPEED;
        while (!b.transit.empty() && b.transit.front() <= 0) { b.water++; b.transit.pop_front(); }
        Building* tank = b.target >= 0 && buildings[b.target].alive && buildings[b.target].type == B_TANK ? &buildings[b.target] : nullptr;
        int64_t wcap = b.WaterCap();
        float rate = b.type == B_GREENHOUSE ? GH_WATER_RATE : b.type == B_LAUNCHER ? 5.0f : b.type == B_QUARTERS ? Q_WATER_RATE : 3.0f;
        if (b.staffed && tank && tank->water > 0 && b.water + (int64_t)b.transit.size() < wcap) {
            b.accum += dt * rate;
            while (b.accum >= 1 && tank->water > 0 && b.water + (int64_t)b.transit.size() < wcap) {
                b.accum -= 1;
                tank->water--;
                b.transit.push_back((float)std::max(1, b.pipeLen));
            }
        } else b.accum = 0;
        if (b.type == B_FISSION || b.type == B_FUSION) continue;  // cooling / fuel water is used in UpdatePower
        if (b.type == B_LAUNCHER) { UpdateLauncher(b, dt); continue; }
        if (b.type == B_QUARTERS) {  // people eat and drink; without food or water they die off
            b.eat += b.residents * EAT_RATE * dt;
            while (b.eat >= 1 && b.food > 0) { b.food--; b.eat -= 1; }
            b.drink += b.residents * DRINK_RATE * dt;
            while (b.drink >= 1 && b.water > 0) { b.water--; b.drink -= 1; }
            bool lacking = b.residents > 0 && ((b.food <= 0 && b.eat >= 1) || (b.water <= 0 && b.drink >= 1));
            b.eat = std::min(b.eat, 1.5f);
            b.drink = std::min(b.drink, 1.5f);
            if (!lacking) { b.starve = 0; continue; }
            b.starve += dt;
            if (b.starve >= DEATH_TIME) {
                b.starve = 0;
                b.residents--;
                deaths++;
                events.push_back(b.food <= 0 ? "A colonist died of hunger: bring food to the living quarters."
                                             : "A colonist died of thirst: connect the living quarters to water tanks.");
            }
            continue;
        }
        int bi = (int)(&b - &buildings[0]);
        if (Linked(bi)) {  // shared workers: the group's workers run as many greenhouses as they can staff
            int pos = 0;
            for (int m : Members(bi)) { if (m == bi) break; if (buildings[m].type == B_GREENHOUSE) pos++; }
            if (pos >= GroupWorking(bi)) continue;
            Gather(bi);  // shared stores
        } else if (!b.staffed) continue;
        // growing
        bool ok = b.food + b.GrowFood() <= GFoodCap(bi) && b.water >= GROW_WATER &&
                  b.mat[E_BASIC_ORG] >= GROW_BASIC && b.mat[E_COMPLEX_ORG] >= GROW_COMPLEX && b.mat[E_NITRATE] >= GROW_NITRATE;
        if (!ok) continue;
        b.progress += dt / GROW_TIME;
        if (b.progress >= 1) {
            b.progress -= 1;
            b.water -= GROW_WATER;
            b.mat[E_BASIC_ORG] -= GROW_BASIC;
            b.mat[E_COMPLEX_ORG] -= GROW_COMPLEX;
            b.mat[E_NITRATE] -= GROW_NITRATE;
            b.food += b.GrowFood();
        }
    }
    // research: points from every working university go to the chosen technology
    researchWait.clear();
    if (research >= 0 && research < TECH_COUNT && !Researched(research)) {
        const TechSpec& T = TECH[research];
        float dp = std::min(ResearchRate() * dt, T.cost - techPoints[research]);
        // materials are used in step with the points: no materials, no progress
        bool ok = dp > 0;
        double need[E_COUNT];
        for (int e = 0; e < E_COUNT && ok; e++) {
            need[e] = matOwed[e] + (double)T.mat.m[e] * dp / T.cost;
            int64_t whole = (int64_t)std::ceil(need[e] - 1e-9);
            if (whole > 0 && Stock(e) < whole) { ok = false; researchWait = std::string("Waiting for ") + ELEM_NAME[e]; }
        }
        if (ok) {
            Cost pay{};
            for (int e = 0; e < E_COUNT; e++) { pay.m[e] = (int64_t)std::floor(need[e]); matOwed[e] = need[e] - pay.m[e]; }
            Pay(pay);
            techPoints[research] += dp;
        }
        if (techPoints[research] >= T.cost - 1e-3f) {
            const TechSpec& t = T;
            Cost rest{};  // round off what is still owed
            for (int e = 0; e < E_COUNT; e++) { rest.m[e] = (int64_t)std::ceil(matOwed[e] - 1e-9); matOwed[e] = 0; }
            Pay(rest);
            SetResearched(research);
            events.push_back(std::string("Research complete: ") + t.name + ". " +
                             (t.kind == TK_BUILDING ? BSPEC[t.type].name : UNIT_NAME[t.type]) +
                             " can now be upgraded to level " + std::to_string(t.level) + ".");
            research = -1;
        }
    }
    for (Building& b : buildings) {
        if (!b.alive || b.type != B_PROCESSOR || !b.staffed) continue;
        if (b.queue.empty()) { b.idleTime += dt; b.progress = 0; continue; }
        b.idleTime = 0;
        if (b.Total() + ORE_TO_MAT > b.Cap()) continue;  // storage full: processing paused
        b.progress += dt / b.ProcessTime();
        if (b.progress >= 1) {
            const OreUnit& o = b.queue.front();
            int64_t sum = 0;
            for (int e = 0; e < E_COUNT; e++) { int64_t v = (int64_t)o.pm[e] * ORE_TO_MAT / 1000; b.mat[e] += v; sum += v; }
            (void)sum;
            b.queue.pop_front();
            b.progress = (b.queue.empty() || !b.staffOn) ? 0 : b.progress - 1;
        }
    }
    // births: one person every BIRTH_TIME into quarters with space and a food and water reserve
    {
        if (homeless > 0) {  // people without a home move into any quarters with room
            for (Building& b : buildings)
                if (b.alive && b.type == B_QUARTERS && homeless > 0) { int m = std::min(homeless, b.Homes() - b.residents); b.residents += m; homeless -= m; }
            if (homeless > 0) {
                homelessT += dt;
                if (homelessT >= DEATH_TIME) { homelessT = 0; homeless--; deaths++; events.push_back("A colonist without a home died: build living quarters."); }
            } else homelessT = 0;
        }
        int best = -1;
        for (size_t i = 0; i < buildings.size(); i++) {
            const Building& b = buildings[i];
            if (!b.alive || b.type != B_QUARTERS || !b.staffed || b.residents >= b.Homes()) continue;
            if (b.food < (b.residents + 1) * EAT_RATE * RESERVE_TIME || b.water < (b.residents + 1) * DRINK_RATE * RESERVE_TIME) continue;
            if (best < 0 || b.residents < buildings[best].residents) best = (int)i;
        }
        if (best >= 0 && homeless == 0) {
            birthT += dt;
            if (birthT >= BIRTH_TIME) { birthT = 0; buildings[best].residents++; births++; }
        } else birthT = 0;
    }
    for (Unit& u : units) {
        if (!u.alive) continue;
        if (!u.staffed) {  // no crew: it stops where it is
            u.note = "No crew: needs " + std::to_string(UNIT_STAFF[u.type]) + " people";
            continue;
        }
        if (u.note.rfind("No crew", 0) == 0) u.note.clear();
        if (u.state == S_WAITING) {
            u.timer += dt;
            bool stuckLoad = u.type == U_TRANSPORT && u.Cargo() > 0 && u.retry == S_TO_DROP;
            if (stuckLoad) u.stuckLoadT += dt;
            if (stuckLoad && u.stuckLoadT >= DUMP_TIME) { DropCargo(u.id, true); continue; }
            if (stuckLoad && u.timer >= 3 && Reroute(u)) continue;
            if (u.timer >= 3) {
                if (u.type == U_TRANSPORT && u.retry == S_TO_PICKUP && u.Cargo() == 0) { u.state = S_IDLE; u.timer = 0; }  // choose a job again
                else if (u.retry == S_TO_UNLOAD) PlanUnload(u);
                else Plan(u, u.retry);
            }
            continue;
        }
        u.pressT = std::max(0.0f, u.pressT - dt);
        if (u.holdT > 0) {  // stepped aside: let the other one pass, then go on
            u.holdT -= dt;
            if (u.holdT <= 0) {
                int st = u.resume;
                u.resume = -1;
                u.note.clear();
                if (st == S_TO_UNLOAD) PlanUnload(u);
                else if (st >= 0) Plan(u, st);
            }
            continue;
        }
        if (u.Moving()) {
            int nxt = u.path[u.pathPos];
            int bl = BlockerAt(nxt, u.id);
            // Roads are two-way: two units driving towards each other pass (they swap tiles).
            // Only a unit going the same way, or a stopped one, holds the next one up.
            if (bl >= 0 && units[bl].Moving() && units[bl].path[units[bl].pathPos] == Idx(u.x, u.y)) bl = -1;
            // Last resort, so nothing stays jammed: after 8 s behind a stopped unit with no way
            // around, it pulls over and lets this one squeeze past.
            if (bl >= 0 && (!units[bl].Moving() || units[bl].stuckT > 1.0f) && u.stuckT >= 8.0f) bl = -1;
            if (bl >= 0) {  // another unit is in the way
                Unit& o = units[bl];
                u.blockT += dt;
                u.stuckT += dt;
                u.stepT = 0;
                bool parked = !o.Moving() || o.stuckT > 1.0f;  // stopped, or stuck itself
                if (!o.Moving()) o.pressT += 2 * dt;  // it is holding someone up
                // behind a stopped unit: react soon; in a queue that moves: be patient
                float limit = parked ? 1.0f : 4.0f;
                if (u.blockT >= limit) {
                    u.blockT = 0;
                    if (parked && CanYield(o) && StepAside(o, u)) {}  // ask the idle one to move over
                    else if (Detour(u, nxt)) {}                      // another way, even a longer one
                    else u.note = "Blocked by another unit";
                }
                continue;
            }
            u.blockT = 0;
            u.stepT += dt;
            float st = StepTime(u);
            while (u.Moving() && u.stepT >= st) {
                int next = u.path[u.pathPos];
                int nx = next % W(), ny = next / W();
                if (!CanStep(u.type, u.x, u.y, nx, ny)) { if (u.state == S_TO_UNLOAD) PlanUnload(u); else Plan(u, u.state); break; }  // terrain changed: re-route
                u.x = nx; u.y = ny;
                u.stuckT = 0;
                u.pathPos++;
                u.stepT -= st;
                if (!u.Moving()) {
                    u.stepT = 0;
                    if (u.note == "Making way for another unit") { u.holdT = std::max(u.holdT, 1.5f); u.path.clear(); u.pathPos = 0; }
                    else Arrived(u);
                }
            }
            continue;
        }
        if (u.type == U_HARVESTER) UpdateHarvester(u, dt);
        else if (u.type == U_GRADER) UpdateGrader(u, dt);
        else UpdateTransport(u, dt);
    }
    Rebalance();  // linked buildings: spread the shared stock back over the group
}

// ------------------------------------------------------------ save format
static const uint32_t GAME_MAGIC = 0x41545347;  // "GSTA"
static const uint32_t GAME_VERSION = 15;  // v2: supplies + preferred processor; v3: water; v4: levels; v5: food; v6: rotation; v7: people; v8: research; v9: transport pickup; v10: 10 levels, research materials, grader; v11: ice boiler, construction sites; v12: power, victory points, launcher, converter; v13: warehouse balancing trips; v14: 9 elements, machine parts, starting kit; v15: building switches (production, power, staffing)

std::vector<uint8_t> Game::Serialize() const {
    ByteWriter w;
    w.U32(GAME_MAGIC);
    w.U32(GAME_VERSION);
    w.F64(time);
    for (int e = 0; e < E_COUNT; e++) w.I64(trashed[e]);
    for (int e = 0; e < E_COUNT; e++) w.I64(supplies[e]);
    std::vector<uint32_t> roads;
    for (size_t i = 0; i < road.size(); i++) if (road[i]) roads.push_back((uint32_t)i);
    w.U32((uint32_t)roads.size());
    for (uint32_t r : roads) w.U32(r);
    std::vector<uint32_t> pipes;
    for (size_t i = 0; i < pipe.size(); i++) if (pipe[i]) pipes.push_back((uint32_t)i);
    w.U32((uint32_t)pipes.size());
    for (uint32_t p : pipes) w.U32(p);
    std::vector<int> remap(buildings.size(), -1);
    uint32_t nb = 0;
    for (size_t i = 0; i < buildings.size(); i++) if (buildings[i].alive) remap[i] = (int)nb++;
    w.U32(nb);
    for (const Building& b : buildings) {
        if (!b.alive) continue;
        w.U8(b.type); w.U16(b.x); w.U16(b.y);
        w.F64(b.progress); w.F64(b.idleTime);
        w.U16((uint32_t)b.queue.size());
        for (const OreUnit& o : b.queue) for (int e = 0; e < E_COUNT; e++) w.U16(o.pm[e]);
        for (int e = 0; e < E_COUNT; e++) w.I64(b.mat[e]);
        w.I64(b.water);
        w.F64(b.accum);
        w.U32((uint32_t)b.rr);
        w.U32((uint32_t)b.transit.size());
        for (float t : b.transit) w.F64(t);
        w.U16((uint32_t)b.level);
        w.I64(b.food);
        w.U8((uint32_t)b.rot);
        w.I32(b.residents);
        w.F64(b.eat); w.F64(b.drink); w.F64(b.starve);
        w.F64(b.charge); w.F64(b.fuelAcc); w.F64(b.accum2); w.I32(b.sel1); w.I32(b.sel2);
        for (int p = 0; p < P_COUNT; p++) w.I64(b.parts[p]);
        w.I32(b.job);
        w.U16((uint32_t)b.orders.size());
        for (int o : b.orders) w.I32(o);
        w.U8((b.prodOn ? 1u : 0u) | (b.powerOn ? 2u : 0u) | (b.staffOn ? 4u : 0u));
    }
    uint32_t nu = 0;
    for (const Unit& u : units) if (u.alive) nu++;
    w.U32(nu);
    for (const Unit& u : units) {
        if (!u.alive) continue;
        w.U8(u.type); w.U16(u.x); w.U16(u.y);
        w.I32(u.digX); w.I32(u.digY);
        w.I32(u.pref >= 0 && u.pref < (int)remap.size() ? remap[u.pref] : -1);
        w.U16((uint32_t)u.ore.size());
        for (const OreUnit& o : u.ore) for (int e = 0; e < E_COUNT; e++) w.U16(o.pm[e]);
        for (int e = 0; e < E_COUNT; e++) w.I64(u.mat[e]);
        w.U16((uint32_t)u.level);
        w.I64(u.food);
        w.U8((uint32_t)u.job);
        w.U8((uint32_t)(u.mode + 1));
        w.I32(u.dest >= 0 && u.dest < (int)remap.size() ? remap[u.dest] : -1);
        w.I32(u.pickup >= 0 && u.pickup < (int)remap.size() ? remap[u.pickup] : -1);
        w.I32(u.gradeX); w.I32(u.gradeY); w.I32(u.gradeH); w.I32(u.gradeR); w.I32(u.fill);
        w.I32(u.src >= 0 && u.src < (int)remap.size() ? remap[u.src] : -1); w.I32(u.elem);
        for (int p = 0; p < P_COUNT; p++) w.I64(u.parts[p]);
    }
    w.U8((uint32_t)difficulty); w.U8(setup ? 1 : 0);
    w.I32(homeless); w.F64(birthT); w.F64(homelessT); w.I32(deaths); w.I32(births);
    w.U16(TECH_COUNT);
    for (int t = 0; t < TECH_COUNT; t++) { w.U8(researched[t]); w.F64(techPoints[t]); }
    w.I32(research);
    for (double o : matOwed) w.F64(o);
    uint32_t ns = 0;
    for (const Site& s : sites) if (s.kind != SITE_UPGRADE || (s.bld >= 0 && s.bld < (int)remap.size() && remap[s.bld] >= 0)) ns++;
    w.U32(ns);
    for (const Site& s : sites) {
        if (s.kind == SITE_UPGRADE && !(s.bld >= 0 && s.bld < (int)remap.size() && remap[s.bld] >= 0)) continue;
        w.U8((uint32_t)s.kind); w.U8((uint32_t)s.type); w.U16((uint32_t)s.x); w.U16((uint32_t)s.y);
        w.U8((uint32_t)s.rot); w.U8((uint32_t)s.level);
        w.I32(s.kind == SITE_UPGRADE ? remap[s.bld] : -1);
        w.F64(s.left); w.F64(s.total);
    }
    w.F64(vp); w.I32(vpTarget); w.U8(won ? 1 : 0); w.I32(popHundreds);
    for (double e : exported) w.F64(e);
    for (double e : exportedParts) w.F64(e);
    for (int p = 0; p < P_COUNT; p++) w.I64(supplyParts[p]);
    w.U8((uint32_t)kitStep);
    w.U16((uint32_t)kitPlaced.size());
    for (const KitPlaced& k : kitPlaced) {
        w.U8((uint32_t)k.kind);
        int uid = -1;  // units are saved in order, without the removed ones
        if (k.kind == TK_UNIT && k.id >= 0 && k.id < (int)units.size() && units[k.id].alive) { uid = 0; for (int j = 0; j < k.id; j++) uid += units[j].alive; }
        w.I32(k.kind == TK_BUILDING ? (k.id >= 0 && k.id < (int)remap.size() ? remap[k.id] : -1) : uid);
        w.I32(k.road);
    }
    return w.b;
}

bool Game::Deserialize(const std::vector<uint8_t>& data, std::string* err) {
    if (data.empty()) return true;  // a fresh copy of a map: nothing built yet
    ByteReader r(data.data(), data.size());
    uint32_t magic = r.U32(), ver = r.U32();
    if (magic != GAME_MAGIC || ver < 1 || ver > GAME_VERSION) { if (err) *err = "unknown game data"; return false; }
    time = r.F64();
    const int ne = ver >= 14 ? E_COUNT : E_COUNT_V1;  // elements stored per list
    for (int e = 0; e < E_COUNT; e++) { trashed[e] = 0; supplies[e] = 0; }
    for (int p = 0; p < P_COUNT; p++) supplyParts[p] = 0;  // older saves: no parts in the lander
    for (int e = 0; e < ne; e++) trashed[e] = r.I64();
    if (ver >= 2) for (int e = 0; e < ne; e++) supplies[e] = r.I64();
    uint32_t nr = r.U32();
    for (uint32_t i = 0; i < nr && r.ok; i++) { uint32_t t = r.U32(); if (t < road.size()) road[t] = 1; }
    if (ver >= 3) {
        uint32_t np = r.U32();
        for (uint32_t i = 0; i < np && r.ok; i++) { uint32_t t = r.U32(); if (t < pipe.size()) pipe[t] = 1; }
    }
    uint32_t nb = r.U32();
    for (uint32_t i = 0; i < nb && r.ok; i++) {
        Building b;
        b.type = (int)r.U8(); b.x = (int)r.U16(); b.y = (int)r.U16();
        b.progress = (float)r.F64(); b.idleTime = (float)r.F64();
        uint32_t q = r.U16();
        for (uint32_t k = 0; k < q && r.ok; k++) { OreUnit o{}; for (int e = 0; e < ne; e++) o.pm[e] = (uint16_t)r.U16(); b.queue.push_back(o); }
        for (int e = 0; e < ne; e++) b.mat[e] = r.I64();
        if (ver >= 3) {
            b.water = r.I64();
            b.accum = (float)r.F64();
            b.rr = r.U32();
            uint32_t nt = r.U32();
            for (uint32_t k = 0; k < nt && r.ok; k++) b.transit.push_back((float)r.F64());
        }
        if (ver >= 4) b.level = std::clamp((int)r.U16(), 1, MAX_LEVEL);
        if (ver < 10) b.level = b.level >= 3 ? 9 : b.level == 2 ? 5 : 1;  // old levels 1-3
        if (ver >= 5) b.food = r.I64();
        if (ver >= 6) b.rot = (int)r.U8() % 6;
        if (ver >= 7) { b.residents = r.I32(); b.eat = (float)r.F64(); b.drink = (float)r.F64(); b.starve = (float)r.F64(); }
        if (ver >= 12) {
            b.charge = std::clamp((float)r.F64(), 0.0f, BATTERY_CAP); b.fuelAcc = (float)r.F64(); b.accum2 = (float)r.F64();
            b.sel1 = std::clamp(r.I32(), -1, E_COUNT + P_COUNT - 1); b.sel2 = std::clamp(r.I32(), -1, E_COUNT - 1);
        }
        if (ver >= 14) {
            for (int p = 0; p < P_COUNT; p++) b.parts[p] = std::max<int64_t>(0, r.I64());
            b.job = r.I32();
            uint32_t no = r.U16();
            for (uint32_t k = 0; k < no && r.ok; k++) { int o = r.I32(); if (o % 16 >= 0 && o % 16 < U_TYPE_COUNT && o / 16 >= 1 && o / 16 <= MAX_LEVEL) b.orders.push_back(o); }
        }
        if (ver >= 15) { uint32_t f = r.U8(); b.prodOn = f & 1; b.powerOn = (f & 2) != 0; b.staffOn = (f & 4) != 0; }
        if (IsShop(b.type) && (b.job < -1 || b.job >= P_COUNT || (b.job >= 0 && ShopOf(b.job) != b.type))) b.job = -1;
        if (IsShop(b.type) && b.sel1 >= 0 && ShopOf(b.sel1) != b.type) b.sel1 = -1;
        if (b.type == B_ASSEMBLY && b.job >= 0 && (b.job % 16 >= U_TYPE_COUNT || b.job / 16 < 1 || b.job / 16 > MAX_LEVEL)) b.job = -1;
        if (b.type == B_CONVERTER && b.sel1 >= E_COUNT) b.sel1 = -1;
        if (!r.ok || b.type >= B_TYPE_COUNT) break;
        std::vector<int> t;
        if (!Footprint(b.type, b.x, b.y, t, b.rot)) continue;
        b.groundLevel = Level(t[0] % W(), t[0] / W());
        buildings.push_back(b);
        for (int k : t) occ[k] = (int)buildings.size() - 1;
    }
    uint32_t nu = r.U32();
    for (uint32_t i = 0; i < nu && r.ok; i++) {
        Unit u;
        u.type = (int)r.U8(); u.x = (int)r.U16(); u.y = (int)r.U16();
        u.digX = r.I32(); u.digY = r.I32();
        if (ver >= 2) u.pref = r.I32();
        uint32_t q = r.U16();
        for (uint32_t k = 0; k < q && r.ok; k++) { OreUnit o{}; for (int e = 0; e < ne; e++) o.pm[e] = (uint16_t)r.U16(); u.ore.push_back(o); }
        for (int e = 0; e < ne; e++) u.mat[e] = r.I64();
        if (ver >= 4) u.level = std::clamp((int)r.U16(), 1, MAX_LEVEL);
        if (ver < 10) u.level = u.level >= 3 ? 9 : u.level == 2 ? 5 : 1;
        if (ver >= 5) {
            u.food = r.I64();
            u.job = std::min((int)r.U8(), JOB_COUNT - 1);
            u.mode = std::clamp((int)r.U8() - 1, MODE_AUTO, JOB_COUNT - 1);
            u.dest = r.I32();
            if (ver >= 9) u.pickup = r.I32();
            if (ver >= 10) {
                u.gradeX = r.I32(); u.gradeY = r.I32(); u.gradeH = r.I32();
                u.gradeR = std::clamp(r.I32(), 0, GRADE_MAX_RADIUS); u.fill = std::max(0, r.I32());
                if (!In(u.gradeX, u.gradeY)) u.gradeX = u.gradeY = -1;
            }
            if (ver >= 13) { u.src = r.I32(); u.elem = std::clamp(r.I32(), -1, E_COUNT - 1); }
            if (ver >= 14) for (int p = 0; p < P_COUNT; p++) u.parts[p] = std::max<int64_t>(0, r.I64());
        }
        if (!r.ok || u.type >= U_TYPE_COUNT || !In(u.x, u.y)) break;
        u.id = (int)units.size();
        units.push_back(u);
    }
    if (ver >= 7) {
        difficulty = std::clamp((int)r.U8(), 0, 2); setup = r.U8() != 0;
        homeless = r.I32(); birthT = (float)r.F64(); homelessT = (float)r.F64(); deaths = r.I32(); births = r.I32();
        if (ver >= 10) {
            int n = r.U16();
            // version 10 had no ice boiler row: its unit rows come one row later now
            auto fix = [&](int t) { if (ver >= 11 || t < 0) return t; int row = t / (MAX_LEVEL - 1); return row >= 8 ? t + (MAX_LEVEL - 1) : t; };
            for (int t = 0; t < n && r.ok; t++) {
                int done = r.U8(); float pts = (float)r.F64();
                int nt = fix(t);
                if (nt < TECH_COUNT) { researched[nt] = done ? 1 : 0; techPoints[nt] = pts; }
            }
            research = fix(r.I32());
            if (research < -1 || research >= TECH_COUNT) research = -1;
            for (double& o : matOwed) o = 0;
            for (int e = 0; e < ne; e++) matOwed[e] = r.F64();
            if (ver >= 11) {
                uint32_t ns = r.U32();
                for (uint32_t i = 0; i < ns && r.ok; i++) {
                    Site s;
                    s.kind = (int)r.U8(); s.type = (int)r.U8(); s.x = (int)r.U16(); s.y = (int)r.U16();
                    s.rot = (int)r.U8() % 6; s.level = std::clamp((int)r.U8(), 1, MAX_LEVEL);
                    s.bld = r.I32();
                    s.left = (float)r.F64(); s.total = (float)r.F64();
                    if (!r.ok || s.kind > SITE_UPGRADE || s.type >= B_TYPE_COUNT || !In(s.x, s.y)) continue;
                    if (s.kind == SITE_UPGRADE) {
                        if (s.bld < 0 || s.bld >= (int)buildings.size()) continue;
                        buildings[s.bld].upgrading = true;
                    } else s.bld = -1;
                    sites.push_back(s);
                }
                RebuildSiteMask();
            }
            if (ver >= 12) {
                vp = r.F64(); vpTarget = std::max(10, r.I32()); won = r.U8() != 0; popHundreds = std::max(0, r.I32());
                for (double& e : exported) e = 0;
                for (int e = 0; e < ne; e++) exported[e] = r.F64();
            }
            if (ver >= 14) {
                for (double& e : exportedParts) e = r.F64();
                for (int p = 0; p < P_COUNT; p++) supplyParts[p] = std::max<int64_t>(0, r.I64());
                kitStep = std::clamp((int)r.U8(), 0, KitCount());
                uint32_t nk = r.U16();
                kitPlaced.clear();
                for (uint32_t k = 0; k < nk && r.ok; k++) { KitPlaced kp; kp.kind = (int)r.U8(); kp.id = r.I32(); kp.road = r.I32(); kitPlaced.push_back(kp); }
            }
        } else if (ver >= 8) {  // the old 3-level tree: level 2 is about level 5 now, level 3 about level 9
            uint32_t old = r.U32();
            r.I32();  // the technology in progress is dropped
            for (int k = 0; k < 20; k++) r.F64();
            for (int k = 0; k < 20; k++) {
                if (!((old >> k) & 1u)) continue;
                int row = k % 10, upTo = k < 10 ? 5 : 9;  // old rows: 8 buildings, harvester, transport
                for (int l = 2; l <= upTo; l++) SetResearched(TechIndex(row, l));
            }
        }
    } else {  // a save from before people: place a first living quarters to continue
        difficulty = 1;
        setup = true;
    }
    // older saves could have two units on one tile: move extras to the nearest free tile
    for (Unit& u : units) {
        bool clash = false;
        for (const Unit& o : units) if (o.id < u.id && o.x == u.x && o.y == u.y) clash = true;
        if (!clash) continue;
        for (int rad = 1; rad < 8 && clash; rad++)
            for (int dy = -rad; dy <= rad && clash; dy++)
                for (int dx = -rad; dx <= rad && clash; dx++) {
                    int nx = u.x + dx, ny = u.y + dy;
                    if (Walkable(u.type, nx, ny) && UnitAt(nx, ny) < 0) { u.x = nx; u.y = ny; clash = false; }
                }
    }
    if (ver < 12) popHundreds = Population() / 100;  // older saves: no points for the people already there
    netDirty = true;
    grpRev = 0xffffffffu; grpN = 0;
    if (!r.ok) { if (err) *err = "game data is damaged"; return false; }
    AssignWorkers();
    // resume what each unit was doing
    for (Unit& u : units) {
        if (u.type == U_HARVESTER) {
            if (u.pref >= (int)buildings.size()) u.pref = -1;
            if ((int)u.ore.size() >= u.OreCap() || (u.digX < 0 && !u.ore.empty())) PlanUnload(u);
            else if (u.digX >= 0) Plan(u, S_TO_DIG);
        } else if (u.type == U_GRADER) {
            if (u.gradeX >= 0) Plan(u, S_TO_GRADE);
        } else {
            if (u.dest >= (int)buildings.size()) u.dest = -1;
            if (u.pickup >= (int)buildings.size() || (u.pickup >= 0 && PickupJob(buildings[u.pickup].type) < 0)) u.pickup = -1;
            u.state = S_IDLE;
        }
    }
    return true;
}

const TechSpec* TECH = BuildTech();
