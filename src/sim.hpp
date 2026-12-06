// Colony Planner: buildings, roads, mobile units and their simulation.
// No graphics code here, so it can be tested on its own.
#pragma once

#include "map.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

// ------------------------------------------------------------- tunables
constexpr int ORE_TO_MAT = 1000;        // material units from one ore unit (split by the tile's per-mille)
constexpr float PROCESS_TIME = 10.0f;   // seconds per ore unit
constexpr int PROC_ORE_CAP = 10;        // ore units waiting in a processor
constexpr int PROC_MAT_CAP = 15000;     // material units stored in a processor
constexpr int WH_MAT_CAP = 100000;      // material units stored in a warehouse
constexpr int TRANSPORT_CAP = 3000;     // material units per trip
constexpr float TRANSPORT_STEP = 3.0f;  // seconds per road tile
constexpr float TRANSPORT_PATIENCE = 15.0f;  // seconds to wait for a full load before leaving with less
constexpr int HARVESTER_CAP = 5;        // ore units carried (assumed)
constexpr float HARVEST_TIME = 2.0f;    // seconds per ore unit dug (assumed)
constexpr float HARVESTER_STEP = 1.5f;  // seconds per tile (assumed)
constexpr int CLIMB_OFFROAD = 1;        // max level change per step off road
constexpr int CLIMB_ROAD = 3;           // max level change between two road tiles
constexpr float PUMP_RATE = 1.0f;       // water units per second per pump
constexpr float BOILER_RATE = 1.5f;     // water units per second from an ice boiler (1 ice unit = 1 water unit)
constexpr float PIPE_SPEED = 1.0f;      // pipeline tiles per second the water travels
constexpr int TANK_CAP = 100000;        // water units per tank facility
// Greenhouse: each growing cycle turns organics and water into food
constexpr float GROW_TIME = 30.0f;      // seconds per cycle
constexpr int GROW_BASIC = 250;         // basic organics used per cycle
constexpr int GROW_COMPLEX = 50;        // complex organics used per cycle
constexpr int GROW_NITRATE = 40;        // nitrates used per cycle (fertiliser)
constexpr int GROW_WATER = 30;          // water used per cycle (about one pump's output)
constexpr int GROW_FOOD = 150;          // food made per cycle
constexpr int GH_BASIC_CAP = 3000;      // basic organics a greenhouse can hold
constexpr int GH_COMPLEX_CAP = 600;     // complex organics a greenhouse can hold
constexpr int GH_NITRATE_CAP = 480;     // nitrates a greenhouse can hold
constexpr int GH_WATER_CAP = 300;       // water a greenhouse can hold
constexpr int GH_FOOD_CAP = 3000;       // food waiting in a greenhouse for a transport
constexpr float GH_WATER_RATE = 2.0f;   // water units per second drawn from a tank
constexpr int FOOD_CAP = 50000;         // food units per food storage
constexpr int GH_FOOD_PICKUP = 1500;    // food a greenhouse collects before a transport comes for it
constexpr int GH_ORDER_MIN = 500;       // organics a greenhouse must lack before a transport brings more
// People
constexpr int QUARTERS_CAP = 50;        // people per living quarters
constexpr int Q_FOOD_CAP = 4000;        // food a living quarters can hold
constexpr int Q_WATER_CAP = 1500;       // water a living quarters can hold
constexpr float EAT_RATE = 0.1f;        // food per person per second (6 per minute)
constexpr float DRINK_RATE = 0.02f;     // water per person per second (1.2 per minute)
constexpr float BIRTH_TIME = 30.0f;     // seconds per new person while there is space, food and water
constexpr float DEATH_TIME = 20.0f;     // seconds per death in quarters out of food or water, or while homeless
constexpr float RESERVE_TIME = 180.0f;  // births only when the quarters holds this many seconds of food and water
constexpr int Q_ORDER_MIN = 400;        // food a quarters must lack before a transport brings more
constexpr float Q_WATER_RATE = 2.0f;    // water units per second drawn from a tank
// Research
constexpr float UNI_RATE = 1.0f;        // research points per second from one level 1 university
constexpr int MAX_LEVEL = 10;
// Each level adds 12% of the level 1 value: level 10 = x2.08
inline float LevelMul(int level) { return 1.0f + 0.12f * (level - 1); }
constexpr int RESEARCH_MAT_PER_POINT = 4;  // materials a technology uses per research point (drawn as it goes, no base metals)
// Grader: flattens the ground during play
constexpr float GRADE_TIME = 4.0f;      // seconds per tile height changed (level 1)
constexpr int GRADER_FILL_CAP = 10;     // tiles of ground it can carry to fill low spots
constexpr int GRADE_MAX_RADIUS = 3;     // biggest area: 37 tiles
// Construction: everything placed is built over time by construction crews
constexpr float ROAD_BUILD_TIME = 4.0f;  // seconds per road tile
constexpr float PIPE_BUILD_TIME = 3.0f;  // seconds per pipeline tile
constexpr float UPGRADE_TIME_SHARE = 0.4f; // an upgrade takes this share of the new level's build time
// Power (kW). Every building but tanks of power and storage draws power while it has its workers.
constexpr float LANDER_POWER = 240.0f;   // the lander's own generator: enough for a first base (survival chain, warehouse, a foundry, a parts depot, an assembly plant and a machine shop)
constexpr float DAY_LENGTH = 600.0f;     // seconds of a day and night (solar panels)
constexpr float SOLAR_PEAK = 40.0f;      // solar array at noon, overhead sun, no atmosphere
constexpr float WIND_PEAK = 25.0f;       // wind turbine at full wind
constexpr float COMBUSTION_POWER = 100.0f, COMBUSTION_FUEL = 1.5f;   // kW, basic organics per second at full load
constexpr float FISSION_POWER = 500.0f, FISSION_FUEL = 0.02f, FISSION_WATER = 1.0f;  // radioactives and water per second
constexpr float FUSION_POWER = 2000.0f, FUSION_WATER = 0.5f;         // water per second (deuterium)
constexpr float BATTERY_CAP = 18000.0f, BATTERY_RATE = 50.0f;       // kJ stored (5 kWh), kW in or out
extern const float POWER_USE[];           // kW each building type draws at level 1
// Victory points
constexpr int VP_PER_100_PEOPLE = 10;     // each new hundred of population (highest reached)
extern const float VP_PER_1000[];          // victory points per 1,000 units exported, by element
constexpr int LAUNCH_PAYLOAD = 5000;       // material units per rocket
constexpr int LAUNCH_PARTS = 60;           // machine parts per rocket (instead of materials)
constexpr float LAUNCH_TIME = 180.0f;      // seconds to prepare a rocket
constexpr int LAUNCH_WATER = 2000;         // water (propellant) per launch, by pipeline
constexpr float CONVERT_TIME = 10.0f;      // seconds per batch
constexpr int CONVERT_BATCH = 1000;        // input units per batch
constexpr float CONVERT_EFFICIENCY = 0.5f; // half the value is lost
constexpr int CREW_PEOPLE = 5;           // free (jobless) people per construction crew, on top of the lander's crew
extern const float BUILD_TIME[];         // seconds to build each building type at level 1

// ---------------------------------------------------------- machine parts
// Materials become machine parts in machine shops (one kind of shop per group of parts);
// parts are stored in parts depots and used by assembly plants (vehicles), upgrades and
// the most complex buildings. Rockets can export them for victory points.
enum PartType { P_FRAME, P_PANEL, P_GEAR, P_HYDRAULIC, P_MOTOR, P_CIRCUIT, P_COUNT };
extern const char* PART_NAME[P_COUNT];
extern const char* PART_SHORT[P_COUNT];
extern const float PART_TIME[P_COUNT];     // seconds for one part in its shop
extern const float PART_VP[P_COUNT];       // victory points per part exported
constexpr int SHOP_PART_CAP = 40;          // parts waiting in a machine shop for a transport
constexpr int PARTS_PICKUP = 10;           // parts a shop collects before a transport comes for them
constexpr int TRANSPORT_PARTS = 40;        // parts a transport carries per trip (level 1)
constexpr int DEPOT_CAP = 2000;            // parts per parts depot
constexpr int ASSEMBLY_QUEUE = 9;          // vehicles waiting in an assembly plant's order list

// ------------------------------------------------------------------ costs
// Paid in material units from the colony stock: lander supplies first, then warehouses.
struct Cost { int64_t m[E_COUNT]; int64_t p[P_COUNT]; };  // materials, machine parts
extern const Cost PART_RECIPE[P_COUNT];  // materials for one part
extern const Cost BUILDING_COST[];   // per BuildingType
extern const Cost UNIT_COST[];       // per UnitType
extern const Cost ROAD_COST;         // per road tile
extern const Cost PIPE_COST;         // per pipeline tile
extern const int64_t START_SUPPLIES[E_COUNT];
extern const int64_t START_PARTS[P_COUNT];
// Build cost at a level (1-10): higher levels cost more in total and use more advanced
// metals, rare earths and organics (from level 4 also nitrates) for the same base metals.
// Only materials: the machine parts of a level come from Game::BuildCost / UpgradeCost.
Cost LevelCost(const Cost& base, int level);
// Difficulty: starting people, how long the first quarters' food and water last, lander supplies
struct DifficultySpec { const char* name; int people; float minutes; int supplyPercent; };
extern const DifficultySpec DIFFICULTY[3];
constexpr int REFUND_PERCENT = 50;   // given back when bulldozing / removing

enum BuildingType { B_PROCESSOR, B_WAREHOUSE, B_PUMP, B_TANK, B_GREENHOUSE, B_FOODSTORE, B_QUARTERS, B_UNIVERSITY, B_BOILER,
                    // power plants and storage
                    B_SOLAR, B_BATTERY, B_COMBUSTION, B_WIND, B_FISSION, B_FUSION,
                    // unlocked by Research methods 6
                    B_LAUNCHER, B_CONVERTER,
                    // production chain: parts storage, machine shops (one per group of parts), vehicles
                    B_DEPOT, B_FABSHOP, B_MECHSHOP, B_ELECSHOP, B_ASSEMBLY,
                    // small 1-tile water sources for pockets too small for a pump or a boiler (they share their research)
                    B_INTAKE, B_ICEDRILL, B_TYPE_COUNT };
constexpr int LEVELED_BUILDINGS = 9;  // the first 9 types have a research row (levels 2-10); the rest have one level
inline bool DrawsWater(int t) { return t == B_PUMP || t == B_INTAKE; }      // from a body of liquid water
inline bool MeltsIce(int t) { return t == B_BOILER || t == B_ICEDRILL; }      // from the ice of its own tiles
inline bool IsWaterSource(int t) { return DrawsWater(t) || MeltsIce(t); }
inline bool IsSmallSource(int t) { return t == B_INTAKE || t == B_ICEDRILL; }
constexpr float SMALL_SOURCE_SHARE = 0.5f;  // a water intake or ice drill gives half the water of a pump or boiler
// The research field a building follows: the water intake shares Pumping, the ice drill Ice melting
inline int TechType(int t) { return t == B_INTAKE ? B_PUMP : t == B_ICEDRILL ? B_BOILER : t; }
inline bool IsPlant(int t) { return t == B_SOLAR || t == B_COMBUSTION || t == B_WIND || t == B_FISSION || t == B_FUSION; }
inline bool IsShop(int t) { return t == B_FABSHOP || t == B_MECHSHOP || t == B_ELECSHOP; }
inline int ShopPart(int shop, int k) { return (shop - B_FABSHOP) * 2 + k; }   // the 2 parts a shop makes (k = 0, 1)
inline int ShopOf(int part) { return B_FABSHOP + part / 2; }
// Rectangular footprints (w x h, anchor = top-left) or, when nAx > 0, a cluster
// of tiles given in axial hex offsets from the anchor tile.
struct BuildingSpec { const char* name; int w, h; int matCap; int nAx; int ax[7][2]; int staff; };
extern const BuildingSpec BSPEC[B_TYPE_COUNT];

enum UnitType { U_HARVESTER, U_TRANSPORT, U_GRADER, U_TYPE_COUNT };
inline bool OffRoad(int unitType) { return unitType != U_TRANSPORT; }  // drives off roads
extern const int UNIT_STAFF[U_TYPE_COUNT];  // people needed to run each unit
// What a transport moves on a trip. It does one kind of job at a time.
enum TransportJob { JOB_MATERIALS, JOB_ORGANICS, JOB_FOOD, JOB_QUARTERS, JOB_BALANCE, JOB_PARTS, JOB_COUNT };
constexpr float DUMP_TIME = 120.0f;  // a loaded transport with nowhere to deliver dumps its load after this long
extern const char* JOB_NAME[JOB_COUNT];
constexpr int MODE_AUTO = -1;  // Unit::mode: pick the most needed job each trip
extern const char* UNIT_NAME[U_TYPE_COUNT];
extern const float ASSEMBLY_TIME[U_TYPE_COUNT];  // seconds in an assembly plant at level 1 (+10% per level)
extern const Cost UPGRADE_PARTS[];                // per building type: parts to reach level 2 (more for higher levels)
// Starting kit: placed for free, one after the other, before the colony lands
struct KitItem { int kind, type; };
constexpr int KIT_COUNT = 6;          // the most items (Hard adds a second transport); Game::KitCount() for this game
extern const KitItem KIT[KIT_COUNT];

// Technology tree: one technology per level (2 to 10) of each kind of building and unit.
// Each needs the level below and, from level 3, a technology from a related field (three
// partners per field, taken in turn); levels 5, 8 and 10 also need Research methods. The
// production rows (depot, shops, assembly) need a related field at level 2 too.
// Research uses points from universities and materials from the colony stock as it goes.
enum TechKind { TK_BUILDING, TK_UNIT };
// name: "Blast furnaces (Ore refining 2)"; title: "Blast furnaces"; field: "Ore refining"
struct TechSpec { const char* name; int kind; int type; int level; int cost; int pre[3]; const char* effect; Cost mat; const char* title; const char* field; };
// Rows: the 9 first buildings, the 3 units, then the parts depot, the 3 machine shops and the assembly
// plant (added last so older saves keep their research where it was)
constexpr int LATE_LEVELED = 5;   // B_DEPOT .. B_ASSEMBLY
constexpr int TECH_ROWS = LEVELED_BUILDINGS + U_TYPE_COUNT + LATE_LEVELED;
constexpr int TECH_COUNT = TECH_ROWS * (MAX_LEVEL - 1);
extern const TechSpec* TECH;                                 // TECH_COUNT entries, built at start
inline int TechIndex(int row, int level) { return row * (MAX_LEVEL - 1) + level - 2; }
inline bool HasLevels(int buildingType) { buildingType = TechType(buildingType); return buildingType < LEVELED_BUILDINGS || (buildingType >= B_DEPOT && buildingType <= B_ASSEMBLY); }
inline int TechRow(int kind, int type) {
    if (kind != TK_BUILDING) return LEVELED_BUILDINGS + type;
    type = TechType(type);
    if (type < LEVELED_BUILDINGS) return type;
    if (type >= B_DEPOT && type <= B_ASSEMBLY) return LEVELED_BUILDINGS + U_TYPE_COUNT + (type - B_DEPOT);
    return -1;
}
int UnlockTech(int buildingType);   // technology a building type needs before it can be built (-1 = none)

enum UnitState {
    S_IDLE, S_TO_DIG, S_DIGGING, S_TO_UNLOAD, S_UNLOADING,  // harvester
    S_TO_PICKUP, S_LOADING, S_TO_DROP, S_DROPPING,           // transport
    S_WAITING,                                               // blocked, retries soon
    S_TO_GRADE, S_GRADING                                    // grader
};
int HexDist(int x0, int y0, int x1, int y1);  // tiles between two hexes (offset coords)
extern const char* STATE_NAME[];

struct OreUnit { uint16_t pm[E_COUNT]; };

struct Building {
    int type = B_PROCESSOR;
    int x = 0, y = 0;            // anchor tile (top-left of the footprint, offset coords)
    int level = 1;               // upgrade level (1 to MAX_LEVEL)
    int groundLevel = 0;         // terrain height of the footprint
    int rot = 0;                 // footprint turned by rot x 60 degrees
    bool alive = true;
    bool upgrading = false;      // a crew is upgrading it (it keeps working at its level meanwhile)
    bool crew = true;            // has its workers (staffed = crew and power)
    bool powered = true;         // got its power this update
    // player switches (building panel)
    bool prodOn = true;          // machine shop: makes parts (off: its workers stay, idle)
    bool powerOn = true;         // takes power from the grid (off: it stops entirely and draws nothing)
    bool staffOn = true;         // gets workers (off: they finish the current task, then leave)
    float output = 0;            // power plant: kW it can give now
    float charge = 0;            // battery: kJ stored
    float fuelAcc = 0;           // fuel used but not yet taken from the stock
    float accum2 = 0;            // reactor: water used but not yet taken from its store
    int sel1 = -1, sel2 = -1;    // launcher: element (or E_COUNT + part) exported (-1 = auto); converter: from / to; shop: part made (-1 = auto)
    int job = -1;                // shop: part being made; assembly plant: vehicle being made (type + 16 x level)
    std::vector<int> orders;     // assembly plant: vehicles ordered (type + 16 x level), first in first out
    int64_t parts[P_COUNT] = {}; // machine shop (made, waiting) / parts depot
    std::string why;             // power plant / launcher / converter: why it is stopped
    std::deque<OreUnit> queue;   // processor: ore waiting
    float progress = 0;          // processor: 0..1 on the current ore unit
    float idleTime = 0;          // processor: seconds since it last had ore to process
    int64_t mat[E_COUNT] = {};   // stored materials (greenhouse: its organics)
    int64_t water = 0;           // tank / greenhouse: water stored
    int64_t food = 0;            // greenhouse (made, waiting) / food storage / quarters
    // living quarters
    int residents = 0;
    float eat = 0, drink = 0;    // fractions of the next food / water unit eaten
    float starve = 0;            // seconds without food or water (a death every DEATH_TIME)
    bool staffed = true;         // has its workers (computed each update)
    // pump
    float accum = 0;             // fraction of the next unit pumped
    std::deque<float> transit;   // seconds left for each unit inside the pipeline
    int target = -1;             // pump: tank it feeds; greenhouse: tank it draws from (-1 = none)
    int pipeLen = 0;             // pipeline tiles to that tank
    bool tankFull = false;       // pump: the tanks are full; greenhouse: the tanks are empty
    std::vector<int> body;       // cached water body tiles
    uint32_t bodyRev = 0xffffffffu;
    int bodyLevel = -1;
    size_t rr = 0;               // round-robin position in the body
    int64_t Total() const { int64_t s = 0; for (int e = 0; e < E_COUNT; e++) s += mat[e]; return s; }
    int64_t PartsTotal() const { int64_t s = 0; for (int p = 0; p < P_COUNT; p++) s += parts[p]; return s; }
    float Mul() const { return LevelMul(level); }
    int64_t Cap() const {  // material storage (same values as BSPEC[type].matCap, grown by level)
        switch (type) {
            case B_PROCESSOR: return (int64_t)(PROC_MAT_CAP * Mul());
            case B_WAREHOUSE: return (int64_t)(WH_MAT_CAP * Mul());
            case B_GREENHOUSE: return GH_BASIC_CAP + GH_COMPLEX_CAP + GH_NITRATE_CAP;
            case B_FOODSTORE: return FOOD_CAP;
            default: return 0;
        }
    }
    int Homes() const { return type == B_QUARTERS ? (int)(QUARTERS_CAP * Mul() + 0.5f) : 0; }  // 50 ... 104
    int64_t FoodCap() const {
        return type == B_FOODSTORE ? (int64_t)(FOOD_CAP * Mul()) : type == B_QUARTERS ? (int64_t)(Q_FOOD_CAP * Mul()) : GH_FOOD_CAP;
    }
    int64_t WaterCap() const {
        return type == B_TANK ? (int64_t)(TANK_CAP * Mul()) : type == B_QUARTERS ? (int64_t)(Q_WATER_CAP * Mul())
             : type == B_LAUNCHER ? LAUNCH_WATER : (type == B_FISSION || type == B_FUSION) ? 600 : GH_WATER_CAP;
    }
    int GrowFood() const { return GROW_FOOD + 12 * (level - 1); }      // 150 ... 258 from the same inputs
    float ProcessTime() const { return PROCESS_TIME / Mul(); }
    float PumpRate() const { return (MeltsIce(type) ? BOILER_RATE : PUMP_RATE) * (IsSmallSource(type) ? SMALL_SOURCE_SHARE : 1.0f) * Mul(); }
    float ResearchRate() const { return UNI_RATE * Mul(); }
    float PowerUse() const { return POWER_USE[type] * Mul(); }
};

struct Unit {
    int id = 0;                  // index in Game::units
    float blockT = 0;            // seconds blocked by another unit
    float holdT = 0;             // seconds to stay put after stepping aside
    int resume = -1;             // trip to plan again after stepping aside (-1 = none)
    float stuckT = 0;            // seconds without moving because of other units
    float pressT = 0;            // how long others have been stuck behind it while it stands still
    int type = U_HARVESTER;
    int level = 1;               // upgrade level (1 to MAX_LEVEL)
    int x = 0, y = 0;            // current tile
    bool alive = true;
    std::vector<int> path;       // tiles still to walk (y * W + x)
    size_t pathPos = 0;
    float stepT = 0;             // seconds into the current step
    int state = S_IDLE;
    int retry = S_IDLE;          // what to try again after S_WAITING
    float timer = 0;
    int digX = -1, digY = -1;    // harvester target column
    int pref = -1;               // harvester: preferred ore processor (-1 = nearest)
    int goalBld = -1;            // building it is driving to
    int bld = -1;                // building being visited
    std::vector<OreUnit> ore;    // harvester cargo
    int64_t mat[E_COUNT] = {};   // transport cargo (materials or organics)
    int64_t parts[P_COUNT] = {}; // transport cargo (machine parts)
    int64_t food = 0;            // transport cargo (food)
    int job = JOB_MATERIALS;     // transport: current trip
    int mode = MODE_AUTO;        // transport: job chosen by the player, or auto
    int dest = -1;               // transport: greenhouse or quarters it is supplying
    int pickup = -1;             // transport: the only facility it collects from (-1 = any)
    int src = -1;                // transport, balancing: warehouse (group) it takes from
    int elem = -1;               // transport, balancing: the material moved (-1 = a mix)
    float stuckLoadT = 0;        // transport: seconds loaded with nowhere to deliver
    bool staffed = true;         // has its crew (computed each update)
    std::string note;            // why it is waiting, for the UI
    bool Moving() const { return pathPos < path.size(); }
    int64_t Cargo() const { int64_t s = food; for (int e = 0; e < E_COUNT; e++) s += mat[e]; return s + PartsCargo(); }
    int64_t PartsCargo() const { int64_t s = 0; for (int p = 0; p < P_COUNT; p++) s += parts[p]; return s; }
    int64_t PartsCap() const { return (int64_t)(TRANSPORT_PARTS * Mul()); }  // 40 ... 83 parts
    float Mul() const { return LevelMul(level); }
    int64_t CargoCap() const { return (int64_t)(TRANSPORT_CAP * Mul()); }   // 3000, 4500, 6000
    int OreCap() const { return (int)(HARVESTER_CAP * Mul() + 0.5f); }       // 5 ... 10
    float DigTime() const { return HARVEST_TIME / Mul(); }
    float GradeTime() const { return GRADE_TIME / Mul(); }
    int FillCap() const { return (int)(GRADER_FILL_CAP * Mul() + 0.5f); }
    // grader job: flatten around (gradeX, gradeY) to height gradeH
    int gradeX = -1, gradeY = -1, gradeH = 0;
    int gradeR = 2;              // radius of the area (0 = one tile)
    int fill = 0;                // grader: tiles of ground carried
};

// A construction site: a building, a road or pipeline tile, or an upgrade, waiting for or
// being worked on by a crew. Its cost is paid when it is placed.
enum SiteKind { SITE_BUILDING, SITE_ROAD, SITE_PIPE, SITE_UPGRADE };
struct Site {
    int kind = SITE_BUILDING;
    int type = 0, x = 0, y = 0, rot = 0, level = 1;
    int bld = -1;                // SITE_UPGRADE: the building
    float left = 0, total = 0;   // seconds of work left / in all
    bool active = false;         // a crew is on it now
    float Done() const { return total > 0 ? 1 - left / total : 1; }
};
enum SiteMask { SM_BUILDING = 1, SM_ROAD = 2, SM_PIPE = 4 };

struct Game {
    Map* map = nullptr;
    std::vector<uint8_t> road;   // per column: 1 = road
    std::vector<uint8_t> pipe;   // per column: 1 = pipeline (may be under a road)
    std::vector<std::string> events;  // messages for the player (UI pops them)
    bool netDirty = true;
    std::vector<int> occ;        // per column: building index or -1
    std::vector<Building> buildings;
    uint32_t layoutRev = 0;      // changes whenever a building appears or goes (the view redraws its pads)
    std::vector<Site> sites;     // construction, oldest first
    std::vector<uint8_t> siteMask;  // per column: SiteMask bits of what is being built there
    int Crews() const;           // crews at work: the lander's, plus one per CREW_PEOPLE jobless people
    float BuildTime(int type, int level) const;  // seconds of work for a new building
    std::string StartBuilding(int type, int x, int y, int rot = 0, int level = 1);  // pays, adds a site
    std::string StartRoad(int x, int y);
    std::string StartPipe(int x, int y);
    int SiteAt(int x, int y, int maskBits) const;    // index of a site on this tile, or -1
    void CancelSite(int i, bool refund);             // refund: everything back (nothing was built yet)
    void RebuildSiteMask();
    int UpgradeSite(int b) const;                    // site upgrading this building, or -1
    // power
    float powerSupply = 0, powerDemand = 0, powerUsed = 0;  // kW this update (supply includes batteries)
    float batteryFlow = 0;       // kW into (+) or out of (-) the batteries
    float Sun() const;           // 0 (night) .. 1 (noon)
    float Wind() const;          // 0 .. 1, gusty
    float PlantOutput(const Building& b) const;      // kW a plant could give now (ignores fuel)
    bool Unlocked(int type) const;
    void UpdatePower(float dt);
    // victory points
    double vp = 0;               // victory points
    int vpTarget = 250;          // chosen at the start
    bool won = false;            // reached the target (the game goes on)
    int popHundreds = 0;         // hundreds of people already counted
    double exported[E_COUNT] = {};
    double exportedParts[P_COUNT] = {};
    void AddVP(double v, const std::string& why);
    std::string SetConvert(int b, int from, int to);
    std::vector<Unit> units;
    double time = 0;
    int64_t trashed[E_COUNT] = {};
    // people
    int difficulty = 1;          // 0 easy, 1 medium, 2 hard
    bool setup = false;          // before landing: the starting kit is being placed
    int KitCount() const { return difficulty == 2 ? KIT_COUNT : KIT_COUNT - 1; }
    int kitStep = 0;             // next starting kit item to place (KIT_COUNT = all placed, ready to land)
    struct KitPlaced { int kind, id, road; };  // what was placed (road: tile of the free road under a transport, or -1)
    std::vector<KitPlaced> kitPlaced;
    int homeless = 0;
    float birthT = 0, homelessT = 0;
    int deaths = 0, births = 0;
    int Population() const;
    int Housing() const;
    int WorkersNeeded() const;
    int Employed() const;
    void StartColony(int difficulty, int vpTarget = 250);                // new game: supplies, then setup
    std::string PlaceKit(int x, int y, int rot);     // places the next starting kit item (free, at once)
    void UndoKit();                                  // takes back the last one
    void Land();                                     // all placed: time starts
    std::string CanPlaceKit(int x, int y, int rot) const;
    const char* QuartersStatus(int q) const;         // "" when fine
    void AssignWorkers();
    // research
    uint8_t researched[TECH_COUNT] = {};  // 1 = done
    int research = -1;           // technology being researched (-1 = none)
    float techPoints[TECH_COUNT] = {};
    double matOwed[E_COUNT] = {}; // research materials used but not yet taken from the stock
    std::string researchWait;    // "" or which material research is waiting for
    bool Researched(int t) const { return t >= 0 && t < TECH_COUNT && researched[t]; }
    void SetResearched(int t) { if (t >= 0 && t < TECH_COUNT) { researched[t] = 1; techPoints[t] = (float)TECH[t].cost; } }
    std::string CanResearch(int t) const;            // "" or why not
    void SetResearch(int t);                         // -1 stops
    float ResearchRate() const;                      // points per second from working universities
    int MaxLevel(int kind, int type) const;          // highest level researched for this thing
    int TechFor(int kind, int type, int level) const;
    Cost BuildCost(int kind, int type, int level) const;    // a new one at this level
    Cost UpgradeCost(int kind, int type, int toLevel) const; // an existing one, from toLevel - 1
    std::string CanUpgrade(int kind, int id) const;  // id = building or unit index; "" or why not
    bool Upgrade(int kind, int id);
    int UpgradeAll(int kind, int type);              // returns how many were upgraded
    const char* UniversityStatus(int u) const;       // "" when researching
    int64_t supplies[E_COUNT] = {};  // lander supplies, not in any building
    int64_t supplyParts[P_COUNT] = {};  // machine parts left in the lander
    int64_t PartStock(int p) const;                   // lander + all parts depots + parts waiting in machine shops
    bool Busy(const Building& b) const;               // in the middle of a task its workers finish before leaving
    const char* StopReason(const Building& b) const;  // why it does not work: switched off, no workers, no power ("" = working)
    // production chain
    std::string OrderUnit(int b, int type, int level);   // b = assembly plant, or -1: the least busy one
    void CancelOrder(int b, int k);                     // k = index in the order list, -1 = the vehicle being made (refunded)
    std::string SetShopPart(int b, int part);           // -1 = auto
    float AssemblyTime(int type, int level) const { return ASSEMBLY_TIME[type] * (1.0f + 0.1f * (level - 1)); }
    int64_t GParts(int b, int p) const;                 // parts depot group: parts (p < 0: all)
    int64_t GPartCap(int b) const;
    int64_t DepotRoomFree(int self) const;              // room in parts depots minus loads on the way

    int64_t Stock(int e) const;                       // supplies + all warehouses + output waiting in foundries
    int64_t FoodStock() const;                        // food in all food storages
    std::string Afford(const Cost& c) const;          // "" or what is missing
    void Pay(const Cost& c);
    void Refund(const Cost& c, int percent = REFUND_PERCENT);
    std::string CommandPrefer(int u, int b);          // b = -1 clears
    std::string CommandPickup(int u, int b);          // transport collects only there; b = -1 clears
    static int PickupJob(int buildingType);           // what a transport does from there (-1 = nothing)

    void Init(Map* m);
    int W() const { return map->W; }
    int H() const { return map->H; }
    bool In(int x, int y) const { return x >= 0 && y >= 0 && x < map->W && y < map->H; }
    int Idx(int x, int y) const { return y * map->W + x; }
    int Level(int x, int y) const { return map->Top(x, y); }
    uint8_t TopMat(int x, int y) const;
    static int Neighbours(int x, int y, int out[6][2]);  // returns 6

    // building / road / unit placement ("" = OK, else the reason it is refused)
    std::string CanPlaceBuilding(int type, int x, int y, int rot = 0, int level = 1) const;
    std::string GroundCheck(int type, int x, int y, int rot, bool sitesBlock) const;  // footprint rules only
    int PlaceBuilding(int type, int x, int y, int rot = 0, int level = 1);  // instant (first quarters, tests)
    int AddBuilding(int type, int x, int y, int rot, int level);            // no checks, no cost
    std::string CanPlaceRoad(int x, int y) const;
    bool PlaceRoad(int x, int y);
    std::string CanPlacePipe(int x, int y) const;
    bool PlacePipe(int x, int y);
    static void AnchorFor(int type, int tx, int ty, int& ax, int& ay);
    bool Occupied(int x, int y, int self) const;      // another unit is (or is about to be) there
    int BlockerAt(int idx, int self) const;           // the unit on (or stepping into) this tile, or -1
    void WaterBody(int b, std::vector<int>& tiles) const;
    int64_t BodyTopUnits(const Building& b) const;
    bool Bulldoze(int x, int y);               // removes a building or road on this tile
    std::string CanPlaceUnit(int type, int x, int y, int level = 1) const;
    int AddUnit(int type, int x, int y, int level = 1);  // checks and pays (tests, pictures)
    int SpawnUnit(int type, int x, int y, int level);    // no checks, no cost (assembly plant, starting kit)
    void RemoveUnit(int u);
    std::string CommandDig(int u, int x, int y);
    std::string CommandGrade(int u, int x, int y);   // grader: level the area around (x, y) to its height
    bool Gradeable(int x, int y, int self) const;     // a tile a grader may change
    void Trash(int b, int elem, int64_t amount);  // elem = -1: all materials
    void SetTransportMode(int u, int mode);       // MODE_AUTO or a TransportJob
    std::string DropCargo(int u, bool automatic = false);  // unload into a building next to it if one takes it, else dump it
    bool Reroute(Unit& u);                        // loaded and stuck: find another place for the load
    // Linked storage: touching warehouses form one store (shared capacity, open while any of
    // them has workers). Touching greenhouses share their stores and workers but each runs its
    // own growing cycle; a food storage touching a greenhouse joins that group.
    mutable std::vector<int> grpOf;                 // leader (lowest index) of each building's group
    mutable std::vector<std::vector<int>> grpMem;   // members, kept at the leader's index
    mutable uint32_t grpRev = 0xffffffffu;
    mutable size_t grpN = 0;
    void RefreshGroups() const;
    int Leader(int b) const;
    const std::vector<int>& Members(int b) const;
    bool Linked(int b) const { return Members(b).size() > 1; }
    bool GroupOpen(int b) const;                  // any member has its workers and power
    int GroupWorking(int b) const;                // greenhouse: how many members' worth of workers the group has
    int64_t GMat(int b, int e) const;             // materials of the group (e < 0: all)
    int64_t GCap(int b) const;                    // warehouse group: capacity
    int64_t GOrgCap(int b, int e) const;          // greenhouse group: basic / complex organics capacity
    int64_t GFood(int b) const;
    int64_t GFoodCap(int b) const;
    bool GHasStore(int b) const;                  // greenhouse group with a food storage in it
    void Gather(int b);                           // move the whole group's stock into b (before using it)
    void Rebalance();                             // spread each group's stock over its members
    int64_t WarehouseRoomFree(int self) const;    // room in warehouses minus loads already on the way
    float BalancePlan(const Unit& u, int& src, int& dst, int& el) const;
    // organics a greenhouse group still lacks (minus what is on the way). With `avail` (basic, complex, nitrates),
    // only what that stock can cover counts. `skip` leaves one transport out; `starving` tells if it is short of an input to grow.
    int64_t OrganicsNeed(int gh, const int64_t* avail = nullptr, int skip = -1, bool* starving = nullptr) const;
    int GreenhouseOf(int b) const;                 // a greenhouse of this group (-1 = none)
    const char* GreenhouseStatus(int gh) const;   // "" when growing
    int UnitAt(int x, int y) const;
    bool Footprint(int type, int x, int y, std::vector<int>& tiles, int rot = 0) const;

    void Update(float dt);

    std::vector<uint8_t> Serialize() const;
    bool Deserialize(const std::vector<uint8_t>& data, std::string* err);

    // movement rules
    bool Walkable(int type, int x, int y) const;
    bool CanStep(int type, int x0, int y0, int x1, int y1) const;
    float StepTime(const Unit& u) const { return (OffRoad(u.type) ? HARVESTER_STEP : TRANSPORT_STEP) / (1.0f + 0.06f * (u.level - 1)); }

private:
    template <class Goal> bool FindPath(int type, int sx, int sy, Goal goal, std::vector<int>& out, int self = -1) const;
    int avoidTile = -1;          // FindPath: a tile that must not be used (set while looking for a detour)
    bool Detour(Unit& u, int blocked);         // same trip, around a blocked tile
    bool StepAside(Unit& m, const Unit& other); // move to a free tile out of the other's way
    bool CanYield(const Unit& o) const;        // parked with nothing to do: can be asked to move
    void UpdateNetwork();
    bool DrawWater(Building& b);
    bool DrawIce(Building& b);
    void UpdateSites(float dt);
    void DestroyBuilding(int b, bool refund);
    bool AdjacentToBuilding(int b, int x, int y) const;
    int AdjacentBuilding(int type, int x, int y, bool needStock) const;
    bool PathFor(const Unit& u, int state, std::vector<int>& out) const;
    bool PathToBuilding(const Unit& u, int b, std::vector<int>& out) const;
    bool ProcHasSpace(int b) const;
    void PlanUnload(Unit& u, int exclude = -1);
    void Wait(Unit& u, int retryState, const std::string& why);
    void Plan(Unit& u, int state);
    void UpdateHarvester(Unit& u, float dt);
    void UpdateTransport(Unit& u, float dt);
    void UpdateGrader(Unit& u, float dt);
    void UpdateLauncher(Building& b, float dt);
    void UpdateConverter(Building& b, float dt);
    void UpdateShop(Building& b, float dt);
    void UpdateAssembly(Building& b, float dt);
    bool SpawnTile(int b, int type, int& x, int& y) const;  // free tile next to an assembly plant for a new vehicle
    bool StartJob(Unit& u);
    int AdjacentFor(const Unit& u, int state, int x, int y) const;
    void Arrived(Unit& u);
};
