// Colony Planner: map data, procedural generation and save files.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

enum Body { BODY_ASTEROID, BODY_MOON, BODY_PLANET, BODY_COUNT };

struct BodySpec {
    const char* name;
    int minSize, maxSize;  // map width/height range, in hex tiles
    int minH, maxH;        // lowest and highest column, in tiles
    int seaMin, seaMax;    // water mean level range (0 = no seas)
};
extern const BodySpec BODY[BODY_COUNT];

enum Mat : uint8_t { M_EMPTY, M_BEDROCK, M_GROUND, M_ICE, M_WATER, M_COUNT };
extern const char* MAT_NAME[M_COUNT];

enum Elem { E_BASE_METAL, E_ADV_METAL, E_RARE_EARTH, E_BASIC_ORG, E_COMPLEX_ORG, E_NITRATE,
            E_SILICON, E_PRECIOUS, E_RADIOACTIVE, E_COUNT };
constexpr int E_COUNT_V1 = 6;  // elements in maps and saves made before silicon, precious metals and radioactives
extern const char* ELEM_NAME[E_COUNT];

static const int ORE_MIN = 37, ORE_MAX = 142;  // ore units in a fresh ground tile: random in this range for each tile
static const int ORE_UNITS = (ORE_MIN + ORE_MAX) / 2;  // the average (89), for estimates
int RandomOreUnits(int x, int y, int z, uint32_t seed);  // ORE_MIN..ORE_MAX, the same for the same tile and seed
static const int WATER_UNITS = 1200;  // units in an ice or water tile (about 1,160-1,240)
static const int OLD_ORE_UNITS = 1200;  // ground tiles in map files before version 4 (version 4: 40)

// One tile of the 3D map. Composition is in per-mille (1/1000) and is the same
// for every unit of the tile; water per-mille = 1000 - sum(pm).
struct Voxel {
    uint8_t mat = M_EMPTY;
    uint16_t units = 0;           // units left in the tile
    uint16_t pm[E_COUNT] = {};    // per-mille of each element
    int WaterPm() const { int s = 0; for (int i = 0; i < E_COUNT; i++) s += pm[i]; return 1000 - s; }
    bool Harvestable() const { return mat == M_GROUND || mat == M_ICE || mat == M_WATER; }
};

enum WaterOpt { WATER_RANDOM, WATER_YES, WATER_NO };

struct GenParams {
    int body = BODY_PLANET;
    int w = 120, h = 120;
    int water = WATER_RANDOM;
    uint32_t seed = 1;
};

struct Map {
    // Attributes saved in the file
    std::string name;          // e.g. "Planet-120x120-1234"
    std::string sourceMap;     // for a save: the map file it was copied from
    uint8_t kind = 0;          // 0 = distributable map, 1 = player save
    int body = BODY_PLANET;
    uint32_t seed = 0;
    int W = 0, H = 0;
    int D = 0;                 // layers stored per column (= highest column)
    int minH = 0, maxH = 0;    // generated lowest/highest column
    int sea = 0;               // water level in tiles (0 = no seas)
    bool hasWater = false;
    int64_t created = 0;       // unix time
    std::vector<Voxel> vox;    // column-major: ((y * W) + x) * D + z

    // Derived (not saved)
    std::vector<uint8_t> top;  // per column: index of highest non-empty tile + 1
    uint32_t revision = 0;     // bumped whenever a tile disappears (for redraws)

    Voxel& At(int x, int y, int z) { return vox[((size_t)y * W + x) * D + z]; }
    const Voxel& At(int x, int y, int z) const { return vox[((size_t)y * W + x) * D + z]; }
    int Top(int x, int y) const { return top[(size_t)y * W + x]; }
    void RecomputeTop(int x, int y);
    void RecomputeAllTops();

    // Removes up to `amount` units from tile (x,y,z). Returns units removed.
    // A harvestable tile that reaches 0 disappears; the bottom layer never does.
    int Harvest(int x, int y, int z, int amount);

    // Terrain editing (map viewer). Ground height = column height without the
    // sea on top. SetGroundHeight adds or removes ground, keeps it inside the
    // body's height range and refills the sea up to sea level.
    bool IsSeaTile(int x, int y, int z) const;
    int GroundHeight(int x, int y) const;
    void SetGroundHeight(int x, int y, int h, bool groundOnly = false);  // groundOnly: raise with ground even over ice
};

// Little-endian byte writer/reader used by the file format.
struct ByteWriter {
    std::vector<uint8_t> b;
    void U8(uint32_t v) { b.push_back((uint8_t)v); }
    void U16(uint32_t v) { U8(v & 0xff); U8(v >> 8); }
    void U32(uint32_t v) { U16(v & 0xffff); U16(v >> 16); }
    void I32(int32_t v) { U32((uint32_t)v); }
    void I64(int64_t v) { U32((uint32_t)((uint64_t)v & 0xffffffffu)); U32((uint32_t)((uint64_t)v >> 32)); }
    void F64(double v) { int64_t i; static_assert(sizeof i == sizeof v, ""); std::memcpy(&i, &v, 8); I64(i); }
    void Str(const std::string& s) { U16((uint32_t)s.size()); b.insert(b.end(), s.begin(), s.end()); }
};
struct ByteReader {
    const uint8_t* p; size_t n, i = 0; bool ok = true;
    ByteReader(const uint8_t* d, size_t len) : p(d), n(len) {}
    uint32_t U8() { if (i >= n) { ok = false; return 0; } return p[i++]; }
    uint32_t U16() { uint32_t a = U8(); return a | (U8() << 8); }
    uint32_t U32() { uint32_t a = U16(); return a | (U16() << 16); }
    int32_t I32() { return (int32_t)U32(); }
    int64_t I64() { uint64_t a = U32(); return (int64_t)(a | ((uint64_t)U32() << 32)); }
    double F64() { int64_t i = I64(); double v; std::memcpy(&v, &i, 8); return v; }
    std::string Str() { uint32_t len = U16(); if (i + len > n) { ok = false; return ""; } std::string s((const char*)p + i, len); i += len; return s; }
};

void GenerateMap(const GenParams& p, Map& m);
std::string DefaultMapName(const GenParams& p);

// `extra` is an optional block stored after the tiles (a game save uses it for
// roads, buildings and units). Plain maps have none.
bool SaveMap(const Map& m, const std::string& path, std::string* err, const std::vector<uint8_t>* extra = nullptr);
bool LoadMap(Map& m, const std::string& path, std::string* err, std::vector<uint8_t>* extra = nullptr);
