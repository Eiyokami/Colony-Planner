// Colony Planner: procedural map generation and the map/save file format.
#include "map.hpp"

#include "raylib.h"  // only for CompressData / DecompressData / MemFree

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

const BodySpec BODY[BODY_COUNT] = {
    {"Asteroid", 24, 52, 4, 8, 0, 0},
    {"Moon", 60, 120, 10, 24, 12, 15},
    {"Planet", 80, 200, 18, 42, 20, 24},
};
const char* MAT_NAME[M_COUNT] = {"Empty", "Bottom layer (bedrock)", "Ground", "Ice", "Water"};
const char* ELEM_NAME[E_COUNT] = {"Base metals", "Advanced metals", "Rare earths",
                                  "Basic organics", "Complex organics", "Nitrates",
                                  "Silicon", "Precious metals", "Radioactives"};

// ------------------------------------------------------------------ random
// Our own hash/PRNG so a seed gives the same map with every compiler.
static uint32_t Hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static uint32_t Hash3(int x, int y, int z, uint32_t seed) {
    return Hash((uint32_t)x * 0x8da6b343U ^ Hash((uint32_t)y * 0xd8163841U ^ Hash((uint32_t)z * 0xcb1ab31fU ^ seed)));
}
static float H01(int x, int y, int z, uint32_t seed) { return (Hash3(x, y, z, seed) & 0xffffff) / 16777216.0f; }
int RandomOreUnits(int x, int y, int z, uint32_t seed) { return ORE_MIN + (int)(Hash3(x, y, z, seed + 4401) % (uint32_t)(ORE_MAX - ORE_MIN + 1)); }

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(Hash(seed ^ 0x9e3779b9U)) {}
    uint32_t Next() { s = Hash(s + 0x6d2b79f5U); return s; }
    float F() { return (Next() & 0xffffff) / 16777216.0f; }
    int Range(int lo, int hi) { return lo + (int)(Next() % (uint32_t)(hi - lo + 1)); }
};

static float Smooth(float t) { return t * t * (3 - 2 * t); }
static float Lerp(float a, float b, float t) { return a + (b - a) * t; }

static float ValueNoise2(float x, float y, uint32_t seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float tx = Smooth(x - xi), ty = Smooth(y - yi);
    float a = H01(xi, yi, 0, seed), b = H01(xi + 1, yi, 0, seed);
    float c = H01(xi, yi + 1, 0, seed), d = H01(xi + 1, yi + 1, 0, seed);
    return Lerp(Lerp(a, b, tx), Lerp(c, d, tx), ty);
}
static float ValueNoise3(float x, float y, float z, uint32_t seed) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y), zi = (int)std::floor(z);
    float tx = Smooth(x - xi), ty = Smooth(y - yi), tz = Smooth(z - zi);
    float v[2];
    for (int k = 0; k < 2; k++) {
        float a = H01(xi, yi, zi + k, seed), b = H01(xi + 1, yi, zi + k, seed);
        float c = H01(xi, yi + 1, zi + k, seed), d = H01(xi + 1, yi + 1, zi + k, seed);
        v[k] = Lerp(Lerp(a, b, tx), Lerp(c, d, tx), ty);
    }
    return Lerp(v[0], v[1], tz);
}
static float Fbm2(float x, float y, uint32_t seed, int oct) {
    float sum = 0, amp = 1, norm = 0;
    for (int i = 0; i < oct; i++) {
        sum += ValueNoise2(x, y, seed + i * 1013) * amp;
        norm += amp; amp *= 0.5f; x *= 2.03f; y *= 2.03f;
    }
    return sum / norm;
}

// Hex column (odd rows shifted right) -> even 2D position for noise
static void HexPos(int x, int y, float& px, float& py) { px = x + 0.5f * (y & 1); py = y * 0.866f; }

// Split `total` into integer parts proportional to w (largest remainder).
static void Distribute(const float* w, int n, int total, uint16_t* out) {
    float sum = 0;
    for (int i = 0; i < n; i++) sum += w[i];
    int given = 0;
    float rem[E_COUNT];
    for (int i = 0; i < n; i++) {
        float exact = sum > 0 ? w[i] / sum * total : 0;
        out[i] = (uint16_t)exact;
        rem[i] = exact - out[i];
        given += out[i];
    }
    while (given < total) {
        int best = 0;
        for (int i = 1; i < n; i++) if (rem[i] > rem[best]) best = i;
        out[best]++; rem[best] = -1; given++;
    }
}

// ----------------------------------------------------------- element tables
// Relative abundance (spec: base metals most common, basic organics almost as
// common, advanced metals common, silicon fairly common, rare earths & nitrates uncommon,
// complex organics, precious metals and radioactives rare)
static const float ELEM_WEIGHT[E_COUNT] = {30, 18, 6, 27, 2, 7, 12, 1.2f, 1.0f};
// Body type flavour
static const float BODY_MOD[BODY_COUNT][E_COUNT] = {
    {1.30f, 1.35f, 1.30f, 0.60f, 0.50f, 0.60f, 1.00f, 1.60f, 1.30f},  // asteroid: metal rich
    {1.10f, 1.10f, 1.20f, 0.75f, 0.60f, 0.90f, 1.25f, 1.10f, 1.20f},  // moon: silicate rich
    {1.00f, 1.00f, 1.00f, 1.15f, 1.30f, 1.15f, 1.00f, 0.85f, 0.90f},  // planet: more organics
};
// Impurities in ice/water tiles
static const float WATER_IMPURITY[E_COUNT] = {0.5f, 0.2f, 0.1f, 1.5f, 0.4f, 1.2f, 0.5f, 0.02f, 0.05f};
// Ground mix used when no other tile gives one (raised ground over ice)
static const uint16_t DEFAULT_PM[E_COUNT] = {300, 80, 30, 240, 80, 90, 140, 20, 20};

// Maps made before version 3 had 6 elements: silicon, precious metals and radioactives are
// taken out of the elements they are usually found with, the same way everywhere.
static void SplitOldElements(Voxel& v) {
    if (v.mat != M_GROUND && v.mat != M_BEDROCK) return;
    int si = v.pm[E_BASE_METAL] / 4 + v.pm[E_BASIC_ORG] / 7, pr = v.pm[E_ADV_METAL] / 18, ra = v.pm[E_RARE_EARTH] / 6;
    v.pm[E_BASE_METAL] -= (uint16_t)(v.pm[E_BASE_METAL] / 4);
    v.pm[E_BASIC_ORG] -= (uint16_t)(v.pm[E_BASIC_ORG] / 7);
    v.pm[E_ADV_METAL] -= (uint16_t)pr;
    v.pm[E_RARE_EARTH] -= (uint16_t)ra;
    v.pm[E_SILICON] = (uint16_t)si; v.pm[E_PRECIOUS] = (uint16_t)pr; v.pm[E_RADIOACTIVE] = (uint16_t)ra;
}

void Map::RecomputeTop(int x, int y) {
    int t = 0;
    for (int z = D - 1; z >= 0; z--) if (At(x, y, z).mat != M_EMPTY) { t = z + 1; break; }
    top[(size_t)y * W + x] = (uint8_t)t;
}
void Map::RecomputeAllTops() {
    top.assign((size_t)W * H, 0);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) RecomputeTop(x, y);
}

int Map::Harvest(int x, int y, int z, int amount) {
    Voxel& v = At(x, y, z);
    if (!v.Harvestable() || amount <= 0) return 0;
    int taken = std::min<int>(amount, v.units);
    v.units = (uint16_t)(v.units - taken);
    if (v.units == 0) {  // depleted: the tile disappears
        v = Voxel();
        RecomputeTop(x, y);
        revision++;
    }
    return taken;
}

std::string DefaultMapName(const GenParams& p) {
    char buf[96];
    snprintf(buf, sizeof buf, "%s-%dx%d-%u", BODY[p.body].name, p.w, p.h, p.seed);
    return buf;
}


// Sea tiles freeze on moons and near the poles of planets.
static bool SeaFrozen(const Map& m, int y, int z) {
    float lat = m.H > 1 ? std::fabs((float)y / (m.H - 1) * 2 - 1) : 0;
    return m.body == BODY_MOON || lat > 0.85f || (z == m.sea - 1 && lat > 0.72f);
}
// Composition and units of an ice or water tile (v.mat already set).
static void WaterComposition(Voxel& v, int x, int y, int z, uint32_t s) {
    float jitter = (Hash3(x, y, z, s + 777) & 0xffff) / 65535.0f;
    int waterPm = v.mat == M_ICE ? 920 + (int)(jitter * 70) : 955 + (int)(jitter * 44);
    float w[E_COUNT];
    for (int e = 0; e < E_COUNT; e++)
        w[e] = WATER_IMPURITY[e] * (0.3f + H01(x, y, z * 8 + e, s + 902));
    Distribute(w, E_COUNT, 1000 - waterPm, v.pm);
    v.units = (uint16_t)(WATER_UNITS - 40 + (int)(H01(x, y, z, s + 903) * 81));  // ~1200
}

// ----------------------------------------------------------- terrain editing
bool Map::IsSeaTile(int x, int y, int z) const {
    const Voxel& v = At(x, y, z);
    if (v.mat == M_WATER) return true;
    return v.mat == M_ICE && hasWater && z > 0 && z < sea && SeaFrozen(*this, y, z);
}
int Map::GroundHeight(int x, int y) const {
    int z = Top(x, y);
    while (z > 1 && (At(x, y, z - 1).mat == M_EMPTY || IsSeaTile(x, y, z - 1))) z--;
    return z;
}
void Map::SetGroundHeight(int x, int y, int h, bool groundOnly) {
    h = std::clamp(h, std::max(1, BODY[body].minH), std::min(D, BODY[body].maxH));
    int g = GroundHeight(x, y);
    if (h > g) {  // new tiles copy the composition of the old surface tile
        Voxel t = At(x, y, g - 1);
        if (groundOnly && t.mat != M_GROUND) {  // over ice: the nearest ground below gives the mix
            int z = g - 2;
            while (z > 0 && At(x, y, z).mat != M_GROUND) z--;
            if (z > 0) t = At(x, y, z);
            else { t = Voxel(); for (int e = 0; e < E_COUNT; e++) t.pm[e] = DEFAULT_PM[e]; }
        }
        if (t.mat == M_BEDROCK || t.mat == M_EMPTY || (groundOnly && t.mat != M_GROUND)) t.mat = M_GROUND;
        for (int z = g; z < h; z++) { At(x, y, z) = t; At(x, y, z).units = (uint16_t)RandomOreUnits(x, y, z, seed + 77); }
    }
    for (int z = h; z < D; z++) At(x, y, z) = Voxel();
    if (hasWater)
        for (int z = h; z < sea && z < D; z++) {
            Voxel& v = At(x, y, z);
            v.mat = SeaFrozen(*this, y, z) ? M_ICE : M_WATER;
            WaterComposition(v, x, y, z, seed);
        }
    RecomputeTop(x, y);
    revision++;
}

// --------------------------------------------------------------- generation
static int HexSteps(int x0, int y0, int x1, int y1) {  // tiles between two hexes (odd-r offset)
    int q0 = x0 - (y0 - (y0 & 1)) / 2, q1 = x1 - (y1 - (y1 & 1)) / 2;
    int dq = q1 - q0, dr = y1 - y0;
    return (std::abs(dq) + std::abs(dr) + std::abs(dq + dr)) / 2;
}

// Flat building areas: level plateaus on dry land away from the poles and peaks, blended
// into the land around them, so a colony has room to build from the start. One larger
// area (the landing zone) is the one nearest the middle of the map. `flat` marks the
// tiles whose surface must be ground (no ice).
static void AddFlatAreas(const GenParams& p, const Map& m, Rng& rng, std::vector<int>& height, std::vector<uint8_t>& flat) {
    const BodySpec& bs = BODY[p.body];
    const int W = m.W, H = m.H, N = W * H;
    int lowOk = m.hasWater ? m.sea + 1 : bs.minH + 1;   // dry, with a step above the sea
    int highOk = bs.maxH - 3;                           // below the snow line
    int rMin = p.body == BODY_ASTEROID ? 3 : p.body == BODY_MOON ? 4 : 5;
    int rMax = p.body == BODY_ASTEROID ? 4 : p.body == BODY_MOON ? 6 : 7;
    int count = std::max(3, N / (p.body == BODY_ASTEROID ? 500 : 1100));
    const int BLEND = 4;
    struct Site { int x, y, r; };
    std::vector<Site> sites;
    auto latOk = [&](int y) { float lat = H > 1 ? std::fabs((float)y / (H - 1) * 2 - 1) : 0; return lat < 0.72f; };
    auto good = [&](int x, int y, int r) {
        if (x < r + 1 || y < r + 1 || x >= W - r - 1 || y >= H - r - 1 || !latOk(y)) return false;
        int dry = 0, all = 0;
        for (int yy = y - r; yy <= y + r; yy++)
            for (int xx = x - r - 1; xx <= x + r + 1; xx++) {
                if (HexSteps(x, y, xx, yy) > r) continue;
                all++;
                if (height[yy * W + xx] >= lowOk) dry++;
            }
        if (dry * 4 < all * 3) return false;  // mostly land already
        for (const Site& s : sites)
            if (HexSteps(x, y, s.x, s.y) < r + s.r + BLEND + 2) return false;
        return true;
    };
    auto flatten = [&](const Site& s) {
        std::vector<int> hs;
        for (int yy = s.y - s.r; yy <= s.y + s.r; yy++)
            for (int xx = s.x - s.r - 1; xx <= s.x + s.r + 1; xx++)
                if (HexSteps(s.x, s.y, xx, yy) <= s.r) hs.push_back(height[yy * W + xx]);
        std::nth_element(hs.begin(), hs.begin() + hs.size() / 2, hs.end());
        int target = std::clamp(hs[hs.size() / 2], lowOk, std::max(lowOk, highOk));
        int R = s.r + BLEND + 2;
        for (int yy = std::max(0, s.y - R); yy <= std::min(H - 1, s.y + R); yy++)
            for (int xx = std::max(0, s.x - R - 1); xx <= std::min(W - 1, s.x + R + 1); xx++) {
                // a ragged edge, so the areas do not look like big hexagons
                float px, py; HexPos(xx, yy, px, py);
                int d = HexSteps(s.x, s.y, xx, yy) + (int)std::lround((Fbm2(px * 0.22f, py * 0.22f, p.seed + 77, 2) - 0.5f) * 5);
                if (HexSteps(s.x, s.y, xx, yy) <= 1) d = 0;  // the middle always stays
                d = std::max(0, d);
                if (d > s.r + BLEND) continue;
                int& h = height[yy * W + xx];
                if (d <= s.r) { h = target; flat[yy * W + xx] = 1; }
                else {
                    float t = (float)(d - s.r) / (BLEND + 1);  // 0 at the edge .. 1 outside
                    h = (int)std::lround(target + (h - target) * t);
                    if (d == s.r + 1) flat[yy * W + xx] = 1;
                }
            }
    };
    // the landing zone: a larger area near the middle
    {
        int r = rMax + (p.body == BODY_ASTEROID ? 0 : 2), best = -1, bestD = 1 << 30;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                int d = HexSteps(x, y, W / 2, H / 2);
                if (d < bestD && height[y * W + x] >= lowOk && good(x, y, r)) { bestD = d; best = y * W + x; }
            }
        if (best >= 0) { sites.push_back({best % W, best / W, r}); flatten(sites.back()); }
    }
    for (int k = 0, tries = 0; k < count && tries < count * 60; tries++) {
        int r = rMin + (int)(rng.F() * (rMax - rMin + 1));
        int x = (int)(rng.F() * W), y = (int)(rng.F() * H);
        if (!good(x, y, r)) continue;
        sites.push_back({x, y, r});
        flatten(sites.back());
        k++;
    }
}

void GenerateMap(const GenParams& p, Map& m) {
    const BodySpec& bs = BODY[p.body];
    Rng rng(p.seed);
    m = Map();
    m.name = DefaultMapName(p);
    m.body = p.body;
    m.seed = p.seed;
    m.W = std::clamp(p.w, bs.minSize, bs.maxSize);
    m.H = std::clamp(p.h, bs.minSize, bs.maxSize);
    m.minH = bs.minH;
    m.maxH = bs.maxH;
    m.D = bs.maxH;
    m.created = (int64_t)time(nullptr);
    if (p.body == BODY_ASTEROID) m.hasWater = false;
    else if (p.water == WATER_YES) m.hasWater = true;
    else if (p.water == WATER_NO) m.hasWater = false;
    else m.hasWater = rng.F() < 0.65f;
    m.sea = m.hasWater ? rng.Range(bs.seaMin, bs.seaMax) : 0;

    const int W = m.W, H = m.H, N = W * H;
    const uint32_t s = p.seed;

    // 1. Height field --------------------------------------------------
    std::vector<float> hf(N);
    float freq = p.body == BODY_ASTEROID ? 0.11f : p.body == BODY_MOON ? 0.05f : 0.028f;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float px, py; HexPos(x, y, px, py);
            float n = Fbm2(px * freq, py * freq, s + 11, 5);
            if (p.body == BODY_PLANET) {  // continents + mountain ridges
                float ridge = 1.0f - std::fabs(Fbm2(px * freq * 2.2f, py * freq * 2.2f, s + 29, 4) * 2 - 1);
                n = n * 0.75f + ridge * ridge * 0.25f * n * 2;
            }
            hf[y * W + x] = n;
        }
    // Craters on asteroids and moons
    if (p.body != BODY_PLANET) {
        int count = N / (p.body == BODY_ASTEROID ? 70 : 220);
        float rMax = p.body == BODY_ASTEROID ? W / 5.0f : W / 9.0f;
        for (int c = 0; c < count; c++) {
            float cx = rng.F() * W, cy = rng.F() * H * 0.866f;
            float r = 1.5f + std::pow(rng.F(), 2.5f) * rMax;
            float depth = 0.12f + rng.F() * 0.2f;
            int y0 = std::max(0, (int)((cy - r * 1.3f) / 0.866f) - 1), y1 = std::min(H - 1, (int)((cy + r * 1.3f) / 0.866f) + 1);
            int x0 = std::max(0, (int)(cx - r * 1.3f) - 1), x1 = std::min(W - 1, (int)(cx + r * 1.3f) + 1);
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    float px, py; HexPos(x, y, px, py);
                    float d = std::sqrt((px - cx) * (px - cx) + (py - cy) * (py - cy)) / r;
                    if (d < 1) hf[y * W + x] -= depth * (1 - d * d);
                    hf[y * W + x] += depth * 0.35f * std::exp(-((d - 1) * (d - 1)) / 0.04f);  // rim
                }
        }
    }
    // Remap to exactly [minH, maxH]; a curve gives planets more lowland (seas)
    float lo = *std::min_element(hf.begin(), hf.end()), hi = *std::max_element(hf.begin(), hf.end());
    float curve = p.body == BODY_PLANET ? 2.1f : p.body == BODY_MOON ? 1.5f : 1.0f;
    std::vector<int> height(N);
    for (int i = 0; i < N; i++) {
        float t = hi > lo ? (hf[i] - lo) / (hi - lo) : 0.5f;
        t = std::pow(t, curve);
        height[i] = bs.minH + (int)std::lround(t * (bs.maxH - bs.minH));
    }
    std::vector<uint8_t> flat(N, 0);
    AddFlatAreas(p, m, rng, height, flat);

    // 2. Fill the 3D tiles ---------------------------------------------
    m.vox.assign((size_t)N * m.D, Voxel());
    float iceThresh = p.body == BODY_ASTEROID ? 0.70f : p.body == BODY_MOON ? 0.72f : 0.78f;
    for (int y = 0; y < H; y++) {
        float lat = H > 1 ? std::fabs((float)y / (H - 1) * 2 - 1) : 0;  // 0 equator .. 1 pole
        for (int x = 0; x < W; x++) {
            float px, py; HexPos(x, y, px, py);
            int h = height[y * W + x];
            // regional element richness for this column (smooth over the map)
            float region[E_COUNT];
            for (int e = 0; e < E_COUNT; e++)
                region[e] = Fbm2(px * 0.07f, py * 0.07f, s + 100 + e * 31, 3);

            for (int z = 0; z < m.D; z++) {
                Voxel& v = m.At(x, y, z);
                if (z < h) {
                    bool ice = false;
                    if (z > 0) {
                        float n = ValueNoise3(px * 0.18f, py * 0.18f, z * 0.45f, s + 55) * 0.7f +
                                  ValueNoise3(px * 0.5f, py * 0.5f, z * 1.1f, s + 56) * 0.3f;
                        ice = n > iceThresh;
                        // polar caps / snow on peaks (surface only)
                        if (z == h - 1 && flat[y * W + x]) ice = false;  // building areas: bare ground
                        else if (z == h - 1) {
                            if (p.body == BODY_PLANET && (lat > 0.88f || h >= bs.maxH - 2)) ice = true;
                            if (p.body == BODY_MOON && lat > 0.82f) ice = true;
                        }
                    }
                    if (ice) {
                        v.mat = M_ICE;
                    } else {
                        v.mat = z == 0 ? M_BEDROCK : M_GROUND;
                        float depth = h > 1 ? (float)(h - 1 - z) / (h - 1) : 0;  // 0 surface .. 1 bottom
                        float w[E_COUNT];
                        for (int e = 0; e < E_COUNT; e++) {
                            float vein = ValueNoise3(px * 0.3f, py * 0.3f, z * 0.4f, s + 300 + e * 17);
                            float dmod = 1;
                            if (e <= E_RARE_EARTH || e == E_PRECIOUS || e == E_RADIOACTIVE) dmod = 0.7f + 0.8f * depth;  // metals deeper
                            else if (e == E_SILICON) dmod = 1;
                            else if (e == E_NITRATE) dmod = 1.25f - 0.6f * depth;
                            else dmod = 1.35f - 0.9f * depth;                            // organics near surface
                            float rich = std::exp(2.2f * (region[e] - 0.5f) + 1.4f * (vein - 0.5f));
                            float jit = 0.8f + 0.4f * H01(x, y, z * 8 + e, s + 901);
                            w[e] = ELEM_WEIGHT[e] * BODY_MOD[p.body][e] * dmod * rich * jit;
                        }
                        Distribute(w, E_COUNT, 1000, v.pm);
                        v.units = (uint16_t)RandomOreUnits(x, y, z, s);
                    }
                } else if (m.hasWater && z < m.sea) {
                    v.mat = SeaFrozen(m, y, z) ? M_ICE : M_WATER;
                }
                if (v.mat == M_ICE || v.mat == M_WATER) WaterComposition(v, x, y, z, s);
            }
        }
    }
    m.RecomputeAllTops();
}

// ------------------------------------------------------------- file format
// Little-endian binary (version 3):
//   "CPLNMAP\0", u32 version, u8 kind, u8 body, u8 hasWater, u32 seed,
//   u16 W, u16 H, u8 D, u8 minH, u8 maxH, u8 sea, i64 created,
//   str name, str sourceMap (u16 length + bytes),
//   u32 rawSize, u32 compSize, DEFLATE-compressed tile data,
//   u32 extraSize, extra bytes (game state in saves; 0 in maps).
// Tile data: for each column (row by row), for z = 0..D-1:
//   u8 mat, u16 units, u16 pm[9]   (21 bytes; versions 1 and 2: pm[6], 15 bytes)
static const char MAGIC[8] = {'C', 'P', 'L', 'N', 'M', 'A', 'P', 0};
static const uint32_t VERSION = 5;  // v2 adds the extra block; v3: 9 elements; v4: 40 ore units per ground tile; v5: 37-142, random per tile. Older files still load
static const int VOX_BYTES = 1 + 2 + 2 * E_COUNT;

bool SaveMap(const Map& m, const std::string& path, std::string* err, const std::vector<uint8_t>* extra) {
    std::vector<uint8_t> raw;
    raw.reserve(m.vox.size() * VOX_BYTES);
    for (const Voxel& v : m.vox) {
        raw.push_back(v.mat);
        raw.push_back(v.units & 0xff); raw.push_back(v.units >> 8);
        for (int e = 0; e < E_COUNT; e++) { raw.push_back(v.pm[e] & 0xff); raw.push_back(v.pm[e] >> 8); }
    }
    int compSize = 0;
    unsigned char* comp = CompressData(raw.data(), (int)raw.size(), &compSize);
    if (!comp) { if (err) *err = "compression failed"; return false; }

    ByteWriter w;
    w.b.insert(w.b.end(), MAGIC, MAGIC + 8);
    w.U32(VERSION);
    w.U8(m.kind); w.U8(m.body); w.U8(m.hasWater ? 1 : 0); w.U32(m.seed);
    w.U16(m.W); w.U16(m.H); w.U8(m.D); w.U8(m.minH); w.U8(m.maxH); w.U8(m.sea);
    w.I64(m.created);
    w.Str(m.name); w.Str(m.sourceMap);
    w.U32((uint32_t)raw.size()); w.U32((uint32_t)compSize);
    w.b.insert(w.b.end(), comp, comp + compSize);
    MemFree(comp);
    uint32_t extraSize = extra ? (uint32_t)extra->size() : 0;
    w.U32(extraSize);
    if (extraSize) w.b.insert(w.b.end(), extra->begin(), extra->end());

    // write to a temp file then rename, so a crash never leaves a broken save
    std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) { if (err) *err = "cannot write " + tmp; return false; }
    bool ok = fwrite(w.b.data(), 1, w.b.size(), f) == w.b.size();
    ok = (fclose(f) == 0) && ok;
    if (ok) { std::remove(path.c_str()); ok = std::rename(tmp.c_str(), path.c_str()) == 0; }
    if (!ok && err) *err = "cannot write " + path;
    return ok;
}

bool LoadMap(Map& out, const std::string& path, std::string* err, std::vector<uint8_t>* extra) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) { if (err) *err = "cannot open " + path; return false; }
    std::vector<uint8_t> data;
    uint8_t buf[65536];
    size_t r;
    while ((r = fread(buf, 1, sizeof buf, f)) > 0) data.insert(data.end(), buf, buf + r);
    fclose(f);

    if (data.size() < 8 || memcmp(data.data(), MAGIC, 8) != 0) { if (err) *err = "not a Colony Planner map"; return false; }
    ByteReader rd(data.data(), data.size());
    rd.i = 8;
    uint32_t version = rd.U32();
    if (version < 1 || version > VERSION) { if (err) *err = "unsupported map version"; return false; }
    Map m;
    m.kind = (uint8_t)rd.U8(); m.body = (int)rd.U8(); m.hasWater = rd.U8() != 0; m.seed = rd.U32();
    m.W = rd.U16(); m.H = rd.U16(); m.D = rd.U8(); m.minH = rd.U8(); m.maxH = rd.U8(); m.sea = rd.U8();
    m.created = rd.I64();
    m.name = rd.Str(); m.sourceMap = rd.Str();
    uint32_t rawSize = rd.U32(), compSize = rd.U32();
    const int ne = version >= 3 ? E_COUNT : E_COUNT_V1, vb = 1 + 2 + 2 * ne;
    size_t expect = (size_t)m.W * m.H * m.D * vb;
    if (!rd.ok || m.body >= BODY_COUNT || m.W <= 0 || m.H <= 0 || m.D <= 0 || rawSize != expect ||
        rd.i + compSize > data.size()) {
        if (err) *err = "map file is damaged";
        return false;
    }
    int outSize = 0;
    unsigned char* raw = DecompressData(data.data() + rd.i, (int)compSize, &outSize);
    if (!raw || (size_t)outSize != expect) { if (raw) MemFree(raw); if (err) *err = "map data is damaged"; return false; }
    m.vox.resize((size_t)m.W * m.H * m.D);
    const uint8_t* q = raw;
    for (Voxel& v : m.vox) {
        v.mat = q[0] < M_COUNT ? q[0] : M_EMPTY;
        v.units = (uint16_t)(q[1] | (q[2] << 8));
        for (int e = 0; e < ne; e++) v.pm[e] = (uint16_t)(q[3 + 2 * e] | (q[4 + 2 * e] << 8));
        if (ne < E_COUNT) SplitOldElements(v);
        if (version < 5 && v.mat == M_GROUND && v.units > 0) {  // 1,200 (v1-3) or 40 (v4) then: same share left of a random full tile
            size_t i = (size_t)(&v - m.vox.data());
            int z = (int)(i % m.D), x = (int)(i / m.D % m.W), y = (int)(i / m.D / m.W);
            double full = version < 4 ? OLD_ORE_UNITS : 40;
            v.units = (uint16_t)std::clamp((int)std::lround(std::min(1.0, v.units / full) * RandomOreUnits(x, y, z, m.seed)), 1, ORE_MAX);
        }
        q += vb;
    }
    MemFree(raw);
    rd.i += compSize;
    if (extra) extra->clear();
    if (version >= 2) {
        uint32_t extraSize = rd.U32();
        if (!rd.ok || rd.i + extraSize > data.size()) { if (err) *err = "save data is damaged"; return false; }
        if (extra) extra->assign(data.begin() + rd.i, data.begin() + rd.i + extraSize);
    }
    m.RecomputeAllTops();
    out = std::move(m);
    return true;
}
