// Colony Planner: map generator & viewer prototype.
// C++17 + raylib. Buildings and vehicles are pre-rendered sprites (sprites.cpp); the rest is drawn with plain triangles: the
// textures are generated in code at start-up. raylib runs on OpenGL 2.1, so it stays
// fast on old machines (F4 turns the textures off).

#include "raylib.h"
#include "rlgl.h"

#include "map.hpp"
#include "sim.hpp"
#include "sprites.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// ----------------------------------------------------------------- geometry
static const float R = 16.0f;                 // hex radius (world units)
static const float ISO = 0.58f;               // vertical squash for the isometric look
static const float SQ3 = 1.7320508f;
static const float COLW = R * SQ3;            // distance between hex centres in a row
static const float ROWH = R * 1.5f * ISO;     // distance between rows
static const float ESTEP = R * 0.42f;         // screen height of one tile layer
static const int PANEL_W = 340, TOP_H = 38, SIDE_W = 224;  // right panel, top bar, left build/terrain menu

// ------------------------------------------------------------------- colours
static Color Rgb(int r, int g, int b, int a = 255) { return Color{(unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a}; }
static Color Mix(Color a, Color b, float t) {
    return Rgb((int)(a.r + (b.r - a.r) * t), (int)(a.g + (b.g - a.g) * t), (int)(a.b + (b.b - a.b) * t), 255);
}
static Color Shade(Color c, float f) {
    auto cl = [](float v) { return (int)std::min(255.0f, std::max(0.0f, v)); };
    return Rgb(cl(c.r * f), cl(c.g * f), cl(c.b * f), c.a);
}
static const int COMP_COUNT = E_COUNT + 1;  // 9 elements + water
static const Color COMP_COL[COMP_COUNT] = {
    {150, 160, 182, 255}, {70, 190, 200, 255}, {195, 110, 225, 255},
    {155, 172, 70, 255},  {60, 205, 110, 255}, {238, 205, 80, 255},
    {176, 196, 222, 255}, {250, 170, 40, 255}, {150, 250, 60, 255}, {80, 150, 238, 255}};
static const char* COMP_NAME[COMP_COUNT] = {"Base metals", "Advanced metals", "Rare earths",
                                            "Basic organics", "Complex organics", "Nitrates",
                                            "Silicon", "Precious metals", "Radioactives", "Water"};
static const char* SHORT_NAME[E_COUNT] = {"Base metal", "Adv. metal", "Rare earth", "Basic org.", "Complex org.", "Nitrate",
                                          "Silicon", "Precious", "Radioactive"};
// Machine parts: one colour per group (the shop that makes them), lighter for the second part
static const Color PART_COL[P_COUNT] = {{196, 170, 140, 255}, {226, 204, 176, 255}, {120, 170, 235, 255},
                                        {160, 200, 250, 255}, {240, 150, 110, 255}, {120, 230, 170, 255}};
static const Color BODY_GROUND[BODY_COUNT] = {{112, 102, 92, 255}, {150, 148, 152, 255}, {176, 112, 74, 255}};

static const Color UI_BG = {24, 26, 34, 255}, UI_PANEL = {32, 35, 46, 255}, UI_LINE = {70, 75, 95, 255};
static const Color UI_TEXT = {225, 228, 235, 255}, UI_DIM = {150, 155, 170, 255}, UI_ACCENT = {255, 200, 70, 255};

static float VoxHash(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (h & 0xffff) / 65535.0f;
}

static Color VoxColor(const Map& m, const Voxel& v, int x, int y, int z) {
    float n = VoxHash(x, y, z);
    switch (v.mat) {
        case M_EMPTY: return Rgb(20, 22, 30);
        case M_BEDROCK: return Shade(Rgb(66, 60, 68), 0.92f + 0.16f * n);
        case M_ICE: return Shade(Rgb(206, 228, 242), 0.95f + 0.06f * n);
        case M_WATER: return Shade(Rgb(40, 96, 176), 0.96f + 0.06f * n);
        default: {
            float r = 0, g = 0, b = 0;
            for (int e = 0; e < E_COUNT; e++) { r += COMP_COL[e].r * v.pm[e]; g += COMP_COL[e].g * v.pm[e]; b += COMP_COL[e].b * v.pm[e]; }
            Color comp = Rgb((int)(r / 1000), (int)(g / 1000), (int)(b / 1000));
            return Shade(Mix(BODY_GROUND[m.body], comp, 0.32f), 0.93f + 0.14f * n);
        }
    }
}

// ----------------------------------------------------------------- drawing
// ------------------------------------------------------------------- fonts
// Titillium Web (UI) and Audiowide (titles), SIL Open Font License, loaded from
// assets/fonts next to the executable. Falls back to raylib's font if missing.
static std::string gFontDir;
struct FontSet { int size; Font f; };
static std::vector<FontSet> gUi, gTitle;
static bool gHaveUi = false, gHaveTitle = false;
static const Font& GetFontSized(std::vector<FontSet>& set, bool& have, const char* file, int size) {
    size = std::clamp(size, 8, 72);
    for (auto& fs : set) if (fs.size == size) return fs.f;
    Font f = GetFontDefault();
    std::string path = gFontDir + file;
    if (FileExists(path.c_str())) {
        f = LoadFontEx(path.c_str(), size, nullptr, 0);
        if (f.texture.id != 0) { SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR); have = true; }
        else f = GetFontDefault();
    }
    set.push_back({size, f});
    return set.back().f;
}
static const Font& UiFont(int size) { return GetFontSized(gUi, gHaveUi, "TitilliumWeb-SemiBold.ttf", size); }
static const Font& TitleFont(int size) { return GetFontSized(gTitle, gHaveTitle, "Audiowide-Regular.ttf", size); }
static float Spacing(int size) { return size * 0.02f; }
static void Txt(const char* t, int x, int y, int size, Color c) {
    size += 2;  // Titillium runs small: everything one notch bigger
    const Font& f = UiFont(size);
    DrawTextEx(f, t, Vector2{(float)x, (float)y - size * 0.12f}, (float)size, Spacing(size), c);
}
static int Measure(const char* t, int size) { size += 2; return (int)MeasureTextEx(UiFont(size), t, (float)size, Spacing(size)).x; }
static void TitleTxt(const char* t, int x, int y, int size, Color c) {
    DrawTextEx(TitleFont(size), t, Vector2{(float)x, (float)y}, (float)size, size * 0.04f, c);
}

static void Tri(Vector2 a, Vector2 b, Vector2 c) { rlVertex2f(a.x, a.y); rlVertex2f(b.x, b.y); rlVertex2f(c.x, c.y); }
static void Quad(Vector2 a, Vector2 b, Vector2 c, Vector2 d, Color col) {
    rlCheckRenderBatchLimit(6);
    rlBegin(RL_TRIANGLES);
    rlColor4ub(col.r, col.g, col.b, col.a);
    Tri(a, b, c); Tri(a, c, d);
    rlEnd();
}
// --------------------------------------------------------------------- app
enum ScreenId { SCR_MENU, SCR_VIEW };
enum ViewMode { VIEW_SURFACE, VIEW_LAYER };
enum Tool { TOOL_SELECT, TOOL_ROAD, TOOL_PIPE, TOOL_PROCESSOR, TOOL_WAREHOUSE, TOOL_PUMP, TOOL_TANK,
            TOOL_HARVESTER, TOOL_TRANSPORT, TOOL_BULLDOZE, TOOL_GREENHOUSE, TOOL_FOODSTORE, TOOL_QUARTERS, TOOL_UNIVERSITY, TOOL_GRADER, TOOL_BOILER,
            TOOL_SOLAR, TOOL_BATTERY, TOOL_COMBUSTION, TOOL_WIND, TOOL_FISSION, TOOL_FUSION, TOOL_LAUNCHER, TOOL_CONVERTER,
            TOOL_DEPOT, TOOL_FABSHOP, TOOL_MECHSHOP, TOOL_ELECSHOP, TOOL_ASSEMBLY, TOOL_INTAKE, TOOL_ICEDRILL, TOOL_COUNT };
static int ToolUnit(int t) { return t == TOOL_HARVESTER ? U_HARVESTER : t == TOOL_TRANSPORT ? U_TRANSPORT : t == TOOL_GRADER ? U_GRADER : -1; }
static int ToolBuilding(int t) {
    return t == TOOL_PROCESSOR ? B_PROCESSOR : t == TOOL_WAREHOUSE ? B_WAREHOUSE : t == TOOL_PUMP ? B_PUMP : t == TOOL_TANK ? B_TANK
         : t == TOOL_GREENHOUSE ? B_GREENHOUSE : t == TOOL_FOODSTORE ? B_FOODSTORE : t == TOOL_QUARTERS ? B_QUARTERS : t == TOOL_UNIVERSITY ? B_UNIVERSITY : t == TOOL_BOILER ? B_BOILER
         : t == TOOL_SOLAR ? B_SOLAR : t == TOOL_BATTERY ? B_BATTERY : t == TOOL_COMBUSTION ? B_COMBUSTION : t == TOOL_WIND ? B_WIND
         : t == TOOL_FISSION ? B_FISSION : t == TOOL_FUSION ? B_FUSION : t == TOOL_LAUNCHER ? B_LAUNCHER : t == TOOL_CONVERTER ? B_CONVERTER
         : t == TOOL_DEPOT ? B_DEPOT : t == TOOL_FABSHOP ? B_FABSHOP : t == TOOL_MECHSHOP ? B_MECHSHOP : t == TOOL_ELECSHOP ? B_ELECSHOP
         : t == TOOL_ASSEMBLY ? B_ASSEMBLY : t == TOOL_INTAKE ? B_INTAKE : t == TOOL_ICEDRILL ? B_ICEDRILL : -1;
}
static int ToolForBuilding(int type) {
    for (int t = 0; t < TOOL_COUNT; t++) if (ToolBuilding(t) == type) return t;
    return TOOL_SELECT;
}
// The tool that places the next item of the starting kit (before landing)
static int KitTool(const Game& g) {
    if (!g.setup || g.kitStep >= g.KitCount()) return 0;  // TOOL_SELECT
    const KitItem& k = KIT[g.kitStep];
    if (k.kind == TK_BUILDING) return ToolForBuilding(k.type);
    return k.type == U_HARVESTER ? TOOL_HARVESTER : k.type == U_TRANSPORT ? TOOL_TRANSPORT : TOOL_GRADER;
}
static const char* BuildingLabel(int type) {
    static const char* L[B_TYPE_COUNT] = {"Foundry", "Warehouse", "Water pump", "Water tanks", "Greenhouse", "Food storage", "Living quarters", "University", "Ice boiler",
                                          "Solar array", "Battery bank", "Combustion plant", "Wind turbine", "Fission reactor", "Fusion reactor",
                                          "Space launcher", "Material converter",
                                          "Parts depot", "Fabrication shop", "Mechanical shop", "Electronics shop", "Assembly plant",
                                          "Water intake", "Ice drill"};
    return L[type];
}
static Color PadColor(int type) {
    static const Color C[B_TYPE_COUNT] = {{64, 68, 80, 255}, {52, 120, 132, 255}, {70, 76, 90, 255}, {44, 84, 140, 255}, {58, 96, 60, 255}, {120, 100, 60, 255}, {96, 84, 110, 255}, {70, 80, 112, 255}, {84, 96, 112, 255},
                                          {40, 56, 96, 255}, {60, 90, 70, 255}, {96, 72, 60, 255}, {80, 96, 104, 255}, {90, 96, 70, 255}, {90, 60, 110, 255},
                                          {100, 100, 110, 255}, {80, 70, 100, 255},
                                          {96, 84, 70, 255}, {100, 86, 70, 255}, {64, 84, 112, 255}, {70, 100, 84, 255}, {104, 96, 72, 255},
                                          {70, 76, 90, 255}, {84, 96, 112, 255}};
    return C[type];
}
static Color EdgeColor(int type) {
    static const Color C[B_TYPE_COUNT] = {{255, 176, 48, 255}, {120, 236, 245, 255}, {120, 200, 255, 255}, {90, 170, 255, 255}, {130, 240, 120, 255}, {250, 214, 110, 255}, {230, 170, 255, 255}, {150, 190, 255, 255}, {200, 235, 255, 255},
                                          {90, 150, 255, 255}, {120, 240, 150, 255}, {255, 140, 90, 255}, {200, 240, 240, 255}, {210, 255, 90, 255}, {240, 130, 255, 255},
                                          {255, 255, 255, 255}, {190, 150, 255, 255},
                                          {226, 204, 176, 255}, {240, 190, 130, 255}, {140, 190, 250, 255}, {130, 240, 180, 255}, {255, 220, 110, 255},
                                          {120, 200, 255, 255}, {200, 235, 255, 255}};
    return C[type];
}

struct FileEntry { fs::path path; std::string label; fs::file_time_type time; };

// Build menu tabs (left side panel)
// Vehicles are not placed: the Vehicles tab orders them from assembly plants.
enum BuildTab { TAB_INFRA, TAB_MINING, TAB_STORAGE, TAB_WATER, TAB_POCKETS, TAB_FARMING, TAB_PEOPLE, TAB_ENERGY, TAB_PLANTS, TAB_SHOPS, TAB_VEHICLES, TAB_EXPORT, TAB_COUNT };
static const char* TAB_NAME[TAB_COUNT] = {"Infra", "Mining", "Storage", "Water", "Pockets", "Farming", "People", "Energy", "Plants", "Shops", "Vehicles", "Export"};
static const int TAB_TOOLS[TAB_COUNT][3] = {{TOOL_ROAD, TOOL_PIPE, -1}, {TOOL_PROCESSOR, -1, -1},
                                            {TOOL_WAREHOUSE, TOOL_DEPOT, -1}, {TOOL_PUMP, TOOL_TANK, TOOL_BOILER}, {TOOL_INTAKE, TOOL_ICEDRILL, -1},
                                            {TOOL_GREENHOUSE, TOOL_FOODSTORE, -1}, {TOOL_QUARTERS, TOOL_UNIVERSITY, -1},
                                            {TOOL_SOLAR, TOOL_WIND, TOOL_BATTERY}, {TOOL_COMBUSTION, TOOL_FISSION, TOOL_FUSION},
                                            {TOOL_FABSHOP, TOOL_MECHSHOP, TOOL_ELECSHOP}, {TOOL_ASSEMBLY, -1, -1},
                                            {TOOL_LAUNCHER, TOOL_CONVERTER, -1}};
static int TabOf(int tool) {
    for (int t = 0; t < TAB_COUNT; t++)
        for (int k = 0; k < 3; k++) if (TAB_TOOLS[t][k] == tool) return t;
    return -1;
}

// Terrain tools (map viewer, before the game starts)
enum TerrainTool { TT_INSPECT, TT_RAISE, TT_LOWER, TT_FLATTEN, TT_SMOOTH, TT_COUNT };
static const char* TT_NAME[TT_COUNT] = {"Inspect", "Raise", "Lower", "Flatten", "Smooth"};
static const int MAX_BRUSH = 4, MAX_UNDO = 30;

// Pictures for the side menu, rendered once with the game's own 3D drawing
enum IconId { IC_ROAD, IC_PIPE, IC_PROCESSOR, IC_WAREHOUSE, IC_PUMP, IC_TANK, IC_HARVESTER, IC_TRANSPORT, IC_GREENHOUSE, IC_FOODSTORE, IC_QUARTERS, IC_UNIVERSITY, IC_GRADER, IC_BOILER,
              IC_SOLAR, IC_BATTERY, IC_COMBUSTION, IC_WIND, IC_FISSION, IC_FUSION, IC_LAUNCHER, IC_CONVERTER,
              IC_DEPOT, IC_FABSHOP, IC_MECHSHOP, IC_ELECSHOP, IC_ASSEMBLY, IC_INTAKE, IC_ICEDRILL,
              IC_RAISE, IC_LOWER, IC_FLATTEN, IC_SMOOTH, IC_COUNT };
static const int ICON_PX = 168;  // drawn at half size for smooth edges

// One undo step: the original columns touched by a brush stroke
struct Stroke { std::vector<int> cols; std::vector<Voxel> vox; };

struct Sample {  // colony statistics, every 5 s of game time (not saved)
    double t;
    int pop, homes;
    int64_t stock[E_COUNT];
    int64_t parts[P_COUNT];
    int64_t food, water;
    float pUsed, pDemand, vp;
};
struct App {
    ScreenId screen = SCR_MENU;
    fs::path baseDir, mapsDir, savesDir;

    // generator settings
    GenParams gp;
    bool square = true;
    std::string seedText;
    bool seedFocus = false;
    std::string nameText;     // map name typed by the player ("" = automatic)
    bool nameFocus = false;
    bool showPipes = false;   // draw pipelines on top of roads
    bool showLabels = true;   // building names and status over the map (N)
    uint32_t seenLayout = 0;
    int selSite = -1;         // tile of the selected construction site (-1 = none)
    int genState = 0;  // 1 = draw "generating" frame, 2 = generate now

    // loaded map
    Map map;
    fs::path mapPath;
    bool playing = false;     // true when the file is a player's save copy
    bool unsaved = false;
    Camera2D cam = {};
    ViewMode mode = VIEW_SURFACE;
    int layer = 0;
    int overlay = -1;         // -1 none, 0..5 elements, 6 water
    bool grid = true, showFps = false;
    int selX = -1, selY = -1, selZ = -1;
    std::vector<Color> topCol;
    std::vector<uint8_t> topTex;    // texture cell of each top tile (255 = none)
    std::vector<uint32_t> topFleck; // up to 2 element specks: element+1 and alpha, 8 bits each
    bool cacheDirty = true;
    float minPm[COMP_COUNT] = {}, maxPm[COMP_COUNT] = {};
    double totals[COMP_COUNT] = {};
    long tileCount[M_COUNT] = {};
    uint32_t seenRevision = 0;
    double statsTime = 0;
    std::vector<Sample> hist;                              // last 30 minutes
    std::vector<std::pair<double, std::string>> eventLog;  // (game time, text)
    int ptab = 1;                                          // right panel tab
    float panelScroll[8] = {};
    int panelContentH[8] = {};
    int64_t lastSelKey = -1;

    // game
    Game game;
    int tool = 0;             // TOOL_*
    int selUnit = -1, selBld = -1;
    bool paused = false;
    int speed = 1;            // 1, 2 or 4
    Vector2 rightPress = {};
    float angle = 0;           // view rotation (radians)
    std::vector<int> order;    // tiles sorted back to front for this angle
    float orderAngle = -999;
    int orderW = 0;
    std::vector<float> facing; // unit heading for drawing
    bool rightMoved = false;

    // layer visuals and side menu
    bool heightCol = false;   // colour tiles by height (H)
    int tab = TAB_INFRA;
    int placeRot = 0;
    int placeLevel = 1;       // level of new buildings and units (up to what is researched)
    bool showTech = false;       // the research window (K)
    int vpChoice = 250;          // victory points to win, chosen with the difficulty
    bool seenWon = false;        // the victory banner was triggered
    double wonAt = -100;         // GetTime() of the banner
    bool askDifficulty = false;  // the "choose a difficulty" box before a game starts         // building footprint rotation (x 60 degrees), R while placing
    int hovX = -1, hovY = -1;
    int hoverTool = -1;       // side menu card under the mouse
    // terrain editing
    int terrTool = TT_INSPECT;
    int brush = 1;            // radius in tiles
    bool stroking = false;
    double strokeNext = 0;
    int flatH = 0;
    std::vector<Stroke> undo;
    std::vector<uint8_t> strokeMark;
    // pictures
    bool iconsReady = false;
    int iconBody = -1;
    RenderTexture2D icons[IC_COUNT] = {};
    RenderTexture2D levelIcons[TECH_ROWS][MAX_LEVEL + 1] = {};  // technology tree: each field's building or vehicle at each level
    int levelIconsDone = 0, levelIconBody = -1;

    std::vector<FileEntry> maps, saves;
    std::string status;
    double statusUntil = 0;
};

// The kind and type a build tool makes (false for roads, pipes and the rest)
static bool ToolThing(int tool, int& kind, int& type) {
    if (ToolBuilding(tool) >= 0) { kind = TK_BUILDING; type = ToolBuilding(tool); return true; }
    if (ToolUnit(tool) >= 0) { kind = TK_UNIT; type = ToolUnit(tool); return true; }
    return false;
}
// Level a new one of this tool is built at: the chosen level, capped by research
static int ToolLevel(const App& a, int tool) {
    int kind, type;
    if (!ToolThing(tool, kind, type) || a.game.setup) return 1;
    return std::min(a.placeLevel, a.game.MaxLevel(kind, type));
}
static void SetStatus(App& a, const std::string& s) { a.status = s; a.statusUntil = GetTime() + 5; }

static uint32_t RandomSeed() {
    return (uint32_t)GetRandomValue(1, 999999);
}

static void ScanFiles(App& a) {
    auto scan = [](const fs::path& dir, const char* ext, std::vector<FileEntry>& out) {
        out.clear();
        std::error_code ec;
        if (!fs::exists(dir, ec)) return;
        for (auto& e : fs::directory_iterator(dir, ec)) {
            if (!e.is_regular_file() || e.path().extension() != ext) continue;
            out.push_back({e.path(), e.path().stem().string(), e.last_write_time(ec)});
        }
        std::sort(out.begin(), out.end(), [](const FileEntry& l, const FileEntry& r) { return l.time > r.time; });
    };
    scan(a.mapsDir, ".cpmap", a.maps);
    scan(a.savesDir, ".cpsave", a.saves);
}

static void ComputeStats(App& a) {
    const Map& m = a.map;
    for (int i = 0; i < COMP_COUNT; i++) { a.minPm[i] = 1000; a.maxPm[i] = 1; a.totals[i] = 0; }
    for (int i = 0; i < M_COUNT; i++) a.tileCount[i] = 0;
    for (const Voxel& v : m.vox) {
        a.tileCount[v.mat]++;
        if (!v.Harvestable()) continue;
        for (int e = 0; e < E_COUNT; e++) {
            if (v.mat == M_GROUND) a.minPm[e] = std::min(a.minPm[e], (float)v.pm[e]);
            a.maxPm[e] = std::max(a.maxPm[e], (float)v.pm[e]);
            a.totals[e] += v.units * v.pm[e] / 1000.0;
        }
        a.totals[E_COUNT] += v.units * v.WaterPm() / 1000.0;
    }
    a.minPm[E_COUNT] = 0;
    a.maxPm[E_COUNT] = 1000;
    for (int i = 0; i < COMP_COUNT; i++) if (a.minPm[i] >= a.maxPm[i]) a.minPm[i] = 0;
}

static Rectangle ViewRect() { return Rectangle{(float)SIDE_W, (float)TOP_H, (float)(GetScreenWidth() - PANEL_W - SIDE_W), (float)(GetScreenHeight() - TOP_H)}; }

static void FitCamera(App& a);

static void OpenMap(App& a, Map&& m, const fs::path& path, bool playing) {
    a.map = std::move(m);
    a.mapPath = path;
    a.playing = playing;
    a.unsaved = false;
    a.mode = VIEW_SURFACE;
    a.layer = std::max(0, a.map.minH - 1);
    a.overlay = -1;
    a.selX = a.selY = a.selZ = -1;
    a.hist.clear(); a.eventLog.clear(); a.ptab = 1;
    a.selUnit = a.selBld = -1;
    a.selSite = -1;
    a.tool = TOOL_SELECT;
    a.terrTool = TT_INSPECT;
    a.stroking = false;
    a.undo.clear();
    a.hovX = a.hovY = -1;
    a.paused = false;
    a.speed = 1;
    a.cacheDirty = true;
    a.game.Init(&a.map);
    a.seenRevision = a.map.revision;
    ComputeStats(a);
    FitCamera(a);
    a.screen = SCR_VIEW;
}

static bool LoadFile(App& a, const fs::path& path, bool playing) {
    Map m;
    std::string err;
    std::vector<uint8_t> extra;
    if (!LoadMap(m, path.string(), &err, &extra)) { SetStatus(a, "Could not load: " + err); return false; }
    OpenMap(a, std::move(m), path, playing);
    if (playing && !a.game.Deserialize(extra, &err)) SetStatus(a, "Game state could not be read: " + err);
    if (playing && a.game.setup) a.tool = KitTool(a.game);
    a.cacheDirty = true;
    SetStatus(a, std::string(playing ? "Continuing saved game " : "Opened map ") + path.filename().string());
    return true;
}

static bool SaveGame(App& a) {
    if (!a.playing) return false;
    std::string err;
    a.map.kind = 1;
    std::vector<uint8_t> extra = a.game.Serialize();
    if (!SaveMap(a.map, a.mapPath.string(), &err, &extra)) { SetStatus(a, "Save failed: " + err); return false; }
    a.unsaved = false;
    SetStatus(a, "Saved " + a.mapPath.filename().string());
    return true;
}

// Map viewer: write terrain edits back to the map file.
static bool SaveMapFile(App& a) {
    if (a.playing) return false;
    std::string err;
    a.map.kind = 0;
    if (!SaveMap(a.map, a.mapPath.string(), &err)) { SetStatus(a, "Save failed: " + err); return false; }
    a.unsaved = false;
    SetStatus(a, "Saved maps/" + a.mapPath.filename().string());
    return true;
}

// Copy the distributable map file into saves/ and continue on the copy.
static void StartPlaying(App& a, int difficulty, int vpTarget) {
    if (a.unsaved && !SaveMapFile(a)) return;
    a.undo.clear();
    a.terrTool = TT_INSPECT;
    char stamp[32];
    time_t t = time(nullptr);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
    std::error_code ec;
    fs::create_directories(a.savesDir, ec);
    fs::path dst = a.savesDir / (a.mapPath.stem().string() + "_" + stamp + ".cpsave");
    if (!fs::copy_file(a.mapPath, dst, fs::copy_options::overwrite_existing, ec)) {
        SetStatus(a, "Could not copy map: " + ec.message());
        return;
    }
    a.map.kind = 1;
    a.map.sourceMap = a.mapPath.filename().string();
    a.mapPath = dst;
    a.playing = true;
    a.game.StartColony(difficulty, vpTarget);
    a.seenWon = false;
    a.tool = KitTool(a.game);
    SaveGame(a);  // records kind=save and the source map name in the copy
    SetStatus(a, "Place the starting kit, then land (saved to saves/" + dst.filename().string() + ")");
}

// ================================================================ 3D-ish view
// Planar (ground) coordinates are rotated around the map centre by the view
// angle, then squashed by ISO and lifted by height: screen = (rx, ry*ISO - h).
struct ViewXf { float c = 1, s = 0, px = 0, py = 0; };
static ViewXf gV;

static float PlanX(int x, int y) { return COLW * (x + 0.5f * (y & 1)) + COLW * 0.5f; }
static float PlanY(int y) { return R * 1.5f * y + R; }
// Upgraded buildings and vehicles stand taller: heights above gHBase are stretched by gHScale
// while one of them is drawn (1 = off)
static float gHScale = 1, gHBase = 0;
static Vector2 Proj(float px, float py, float h) {
    if (gHScale != 1 && h > gHBase) h = gHBase + (h - gHBase) * gHScale;
    float dx = px - gV.px, dy = py - gV.py;
    return Vector2{dx * gV.c - dy * gV.s + gV.px, (dx * gV.s + dy * gV.c + gV.py) * ISO - h};
}
static float DepthOf(float px, float py) { float dx = px - gV.px, dy = py - gV.py; return dx * gV.s + dy * gV.c; }
// Inverse of Proj for a known height
static Vector2 Unproj(Vector2 w, float h) {
    float rx = w.x - gV.px, ry = (w.y + h) / ISO - gV.py;
    return Vector2{rx * gV.c + ry * gV.s + gV.px, -rx * gV.s + ry * gV.c + gV.py};
}

static void SetView(App& a) {
    gV.c = std::cos(a.angle);
    gV.s = std::sin(a.angle);
    gV.px = COLW * (a.map.W + 0.5f) / 2;
    gV.py = R * 1.5f * a.map.H / 2;
}

static float ElevPx(const App& a, int s) { return a.mode == VIEW_SURFACE ? (s - a.map.minH) * ESTEP : 0; }
static float TileH(const App& a, int x, int y) { return ElevPx(a, a.map.Top(x, y)); }
static Vector2 TileTop(const App& a, int x, int y) { return Proj(PlanX(x, y), PlanY(y), TileH(a, x, y)); }

// Edge i of a pointy-top hex joins corner i and i+1; its neighbour, odd rows shifted right
static bool EdgeNeighbour(const Map& m, int x, int y, int i, int& nx, int& ny) {
    static const int EV[6][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
    static const int OD[6][2] = {{1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 0}, {0, -1}};
    const int* d = (y & 1) ? OD[i] : EV[i];
    nx = x + d[0]; ny = y + d[1];
    return nx >= 0 && ny >= 0 && nx < m.W && ny < m.H;
}

// Per-frame hex corner offsets on screen and which walls face the viewer
static float gCX[6], gCY[6];
static bool gWallVis[6];
static float gWallShade[6];
static void PrepareHex() {
    for (int i = 0; i < 6; i++) {
        float ang = (-90.0f + 60.0f * i) * DEG2RAD;
        float ox = std::cos(ang) * R, oy = std::sin(ang) * R;
        gCX[i] = ox * gV.c - oy * gV.s;
        gCY[i] = (ox * gV.s + oy * gV.c) * ISO;
        float na = (-60.0f + 60.0f * i) * DEG2RAD;
        float nx = std::cos(na), ny = std::sin(na);
        float sy = nx * gV.s + ny * gV.c, sx = nx * gV.c - ny * gV.s;
        gWallVis[i] = sy > 0.02f;
        gWallShade[i] = 0.5f + 0.22f * sy - 0.18f * sx;  // light from the upper left
    }
}

static void HexTopAt(Vector2 c, Color col) {
    Vector2 v[6];
    for (int i = 0; i < 6; i++) v[i] = Vector2{c.x + gCX[i], c.y + gCY[i]};
    rlCheckRenderBatchLimit(12);
    rlBegin(RL_TRIANGLES);
    rlColor4ub(col.r, col.g, col.b, col.a);
    Tri(v[0], v[1], v[2]); Tri(v[0], v[2], v[3]); Tri(v[0], v[3], v[4]); Tri(v[0], v[4], v[5]);
    rlEnd();
}
static void HexOutlineAt(Vector2 c, Color col, float thick) {
    for (int i = 0; i < 6; i++) {
        int j = (i + 1) % 6;
        DrawLineEx(Vector2{c.x + gCX[i], c.y + gCY[i]}, Vector2{c.x + gCX[j], c.y + gCY[j]}, thick, col);
    }
}
static Vector2 EdgeMid(Vector2 c, int i, float f = 1.0f) {
    int j = (i + 1) % 6;
    return Vector2{c.x + (gCX[i] + gCX[j]) * 0.5f * f, c.y + (gCY[i] + gCY[j]) * 0.5f * f};
}

static void Poly(const Vector2* v, int n, Color col) {  // convex fan
    rlCheckRenderBatchLimit(3 * n);
    rlBegin(RL_TRIANGLES);
    rlColor4ub(col.r, col.g, col.b, col.a);
    for (int i = 1; i + 1 < n; i++) Tri(v[0], v[i], v[i + 1]);
    rlEnd();
}

static void RebuildOrder(App& a) {
    const Map& m = a.map;
    int N = m.W * m.H;
    a.order.resize(N);
    std::vector<float> d(N);
    for (int y = 0; y < m.H; y++)
        for (int x = 0; x < m.W; x++) { d[y * m.W + x] = DepthOf(PlanX(x, y), PlanY(y)); a.order[y * m.W + x] = y * m.W + x; }
    std::sort(a.order.begin(), a.order.end(), [&](int l, int r) { return d[l] < d[r]; });
    a.orderAngle = a.angle;
    a.orderW = m.W;
}

// ------------------------------------------------------- procedural textures
// One 2048x2048 atlas of 8x8 cells (256 px), all generated here at start-up (no image
// files). Terrain cells are grey detail multiplied by the tile colour; the "fleck" cells
// are coloured specks drawn over a tile, stronger where that element is rich.
enum TexCell { TX_WHITE, TX_GROUND_AST, TX_GROUND_MOON, TX_GROUND_PLANET, TX_ICE, TX_WATER, TX_BEDROCK,
               TX_FLECK0, TX_PLATE = TX_FLECK0 + E_COUNT, TX_CONCRETE, TX_HULL, TX_PAD, TX_SOLAR, TX_CORRUGATED, TX_TREAD, TX_CELLS };
static const int AT_CELL = 256, AT_GRID = 8, AT_SIZE = AT_CELL * AT_GRID;
static Texture2D gAtlas{};
static bool gTex = false;      // textures ready and switched on (F4)
static int gSurf = -1;         // texture cell for Prism (buildings, units); -1 = plain colour
static const float TEX_MEAN = 0.86f;  // average texture brightness: colours are lifted to make up for it

static float THash(int x, int y, int s) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
}
static float VNoise(float x, float y, int s) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = THash(xi, yi, s), b = THash(xi + 1, yi, s), c = THash(xi, yi + 1, s), d = THash(xi + 1, yi + 1, s);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float Fbm(float x, float y, int s, int oct = 4) {
    float v = 0, amp = 0.5f, tot = 0;
    for (int o = 0; o < oct; o++) { v += VNoise(x, y, s + o * 31) * amp; tot += amp; x *= 2.03f; y *= 2.03f; amp *= 0.5f; }
    return v / tot;
}
// Cellular noise: distance to the nearest and second nearest feature point, and the nearest cell's id
static void Cells(float x, float y, int s, float& f1, float& f2, int& id, float* dx = nullptr, float* dy = nullptr) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    f1 = f2 = 9; id = 0;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
            int cx = xi + i, cy = yi + j;
            float px = cx + THash(cx, cy, s), py = cy + THash(cx, cy, s + 7);
            float ddx = x - px, ddy = y - py, d = std::sqrt(ddx * ddx + ddy * ddy);
            if (d < f1) { f2 = f1; f1 = d; id = cx * 7919 + cy * 104729; if (dx) { *dx = ddx; *dy = ddy; } }
            else if (d < f2) f2 = d;
        }
}
static unsigned char U8(float v) { return (unsigned char)std::clamp((int)std::lround(v * 255), 0, 255); }

// grey value 0..1 of a terrain or surface cell at pixel (x, y)
static float CellGrey(int cell, float x, float y) {
    switch (cell) {
        case TX_GROUND_PLANET: {  // soil: grain, pebbles, dry cracks
            float v = 0.80f + 0.16f * Fbm(x / 48, y / 48, 11) + 0.10f * (Fbm(x / 6, y / 6, 12, 2) - 0.5f);
            float f1, f2; int id;
            Cells(x / 14, y / 14, 13, f1, f2, id);
            if (THash(id, 1, 14) > 0.55f && f1 < 0.32f) v += 0.10f * (1 - f1 / 0.32f) - 0.05f;
            float r = std::fabs(Fbm(x / 40, y / 40, 15) - 0.5f);
            if (r < 0.009f) v -= 0.18f * (1 - r / 0.009f);
            return v;
        }
        case TX_GROUND_MOON: {  // regolith: fine dust and small craters
            float v = 0.84f + 0.10f * Fbm(x / 30, y / 30, 21) + 0.10f * (Fbm(x / 3, y / 3, 22, 2) - 0.5f);
            float f1, f2; int id;
            Cells(x / 64, y / 64, 23, f1, f2, id);
            float rr = 0.12f + 0.25f * THash(id, 2, 24);
            if (THash(id, 3, 25) > 0.72f) {
                if (f1 < rr * 0.8f) v -= 0.12f * (1 - f1 / (rr * 0.8f));
                else if (f1 < rr) v += 0.07f * (1 - (f1 - rr * 0.8f) / (rr * 0.2f));
            }
            v += 0.05f * (Fbm(x / 12, y / 12, 26, 3) - 0.5f);
            return v;
        }
        case TX_GROUND_AST: {  // broken rock: faceted chunks with dark gaps
            float f1, f2; int id, dummy;
            Cells(x / 22, y / 22, 31, f1, f2, id);
            float v = 0.74f + 0.20f * THash(id, 4, 32) + 0.08f * (Fbm(x / 5, y / 5, 33, 2) - 0.5f);
            if (f2 - f1 < 0.06f) v -= 0.28f * (1 - (f2 - f1) / 0.06f);
            float g1, g2; Cells(x / 7, y / 7, 34, g1, g2, dummy);
            if (g2 - g1 < 0.05f) v -= 0.08f;
            return v;
        }
        case TX_ICE: {  // smooth with long thin cracks and sparkles
            float v = 0.90f + 0.08f * Fbm(x / 60, y / 60, 41);
            float f1, f2; int id;
            Cells(x / 40 + 0.3f * Fbm(x / 20, y / 20, 42), y / 40, 43, f1, f2, id);
            if (f2 - f1 < 0.025f) v -= 0.16f * (1 - (f2 - f1) / 0.025f);
            if (THash((int)x, (int)y, 44) > 0.997f) v = 1;
            return v;
        }
        case TX_WATER: {  // ripples (the window drifts over time)
            float wx = x / 26 + 0.6f * Fbm(x / 50, y / 50, 51), wy = y / 26 + 0.6f * Fbm(x / 50, y / 50, 52);
            float f1, f2; int id;
            Cells(wx, wy, 53, f1, f2, id);
            float e = std::clamp(1 - (f2 - f1) / 0.18f, 0.0f, 1.0f);
            return 0.74f + 0.26f * e * e;
        }
        case TX_BEDROCK: {  // dark strata
            float w = y / 9 + 4 * Fbm(x / 70, y / 70, 61);
            return 0.72f + 0.12f * std::sin(w) + 0.10f * Fbm(x / 8, y / 8, 62, 3);
        }
        case TX_PLATE: {  // metal panels: seams, bevels, rivets, grime streaks
            const int PW = 64, PH = 48;
            int ix = (int)x, iy = (int)y;
            int px = ix / PW, py = iy / PH, lx = ix % PW, ly = iy % PH;
            float v = 0.86f + 0.08f * THash(px, py, 71);
            if (lx < 2 || ly < 2) v = 0.55f;
            else if (lx < 4 || ly < 4) v += 0.08f;
            else if (lx > PW - 3 || ly > PH - 3) v -= 0.08f;
            for (int cx : {6, PW - 6}) for (int cy : {6, PH - 6}) {
                float d = std::hypot((float)(lx - cx), (float)(ly - cy));
                if (d < 2.2f) v = d < 1.2f ? 1.0f : 0.6f;
            }
            v -= 0.10f * std::max(0.0f, Fbm(x / 6, y / 60, 72) - 0.55f) * 3;
            v += 0.04f * (Fbm(x / 3, y / 3, 73, 2) - 0.5f);
            return v;
        }
        case TX_CONCRETE: {
            float v = 0.84f + 0.10f * Fbm(x / 20, y / 20, 81) + 0.08f * (Fbm(x / 2.5f, y / 2.5f, 82, 2) - 0.5f);
            int iy = (int)y % 64, ix = (int)x % 64;
            if (iy < 1) v -= 0.12f;
            if (std::hypot((float)(ix - 32), (float)(iy - 32)) < 2.0f) v -= 0.25f;
            if (THash((int)x, (int)y, 83) > 0.985f) v -= 0.2f;
            return v;
        }
        case TX_HULL: {  // vehicle panels and weathering
            const int PW = 48, PH = 32;
            int ix = (int)x, iy = (int)y, lx = ix % PW, ly = iy % PH;
            float v = 0.88f + 0.06f * THash(ix / PW, iy / PH, 91);
            if (lx < 2 || ly < 2) v = 0.6f;
            if ((lx == 5 || lx == PW - 5) && (ly == 5 || ly == PH - 5)) v = 0.55f;
            v -= 0.14f * std::max(0.0f, Fbm(x / 14, y / 14, 92) - 0.6f) * 3;
            if (std::fabs(Fbm(x / 30, y / 30, 93) - 0.5f) < 0.004f) v += 0.1f;  // scratches
            return v;
        }
        case TX_PAD: {  // tread plate
            int ix = (int)x % 16, iy = (int)y % 16;
            int a = (ix + iy) % 16, b = (ix - iy + 16) % 16;
            float v = 0.82f + 0.05f * Fbm(x / 30, y / 30, 101);
            if ((a > 6 && a < 9) && ((int)x / 8 + (int)y / 8) % 2 == 0) v += 0.14f;
            if ((b > 6 && b < 9) && ((int)x / 8 + (int)y / 8) % 2 == 1) v += 0.14f;
            if ((int)x % 128 < 2 || (int)y % 128 < 2) v = 0.6f;
            return v;
        }
        case TX_SOLAR: {  // photovoltaic cells with bus bars
            int ix = (int)x % 32, iy = (int)y % 32;
            float v = 0.78f + 0.12f * (1 - (ix + iy) / 64.0f);
            if (ix < 1 || iy < 1) v = 1.0f;
            if (ix == 11 || ix == 22) v = 0.95f;
            return v;
        }
        case TX_CORRUGATED: {
            float v = 0.84f + 0.12f * std::sin(x * 0.75f);
            v -= 0.08f * std::max(0.0f, Fbm(x / 10, y / 50, 111) - 0.5f) * 2;
            if ((int)y % 96 < 2) v = 0.62f;
            return v;
        }
        case TX_TREAD: {
            int iy = (int)y % 12;
            float v = iy < 6 ? 0.95f : 0.62f;
            return v + 0.05f * (Fbm(x / 4, y / 4, 121, 2) - 0.5f);
        }
        default: return 1;
    }
}
// coloured specks of an element: returns alpha (0 = nothing) and the colour
static float FleckAt(int e, float x, float y, Color& col) {
    float f1, f2; int id;
    switch (e) {
        case E_BASE_METAL: {  // silvery grains
            float dx, dy;
            Cells(x / 9, y / 9, 201, f1, f2, id, &dx, &dy);
            if (THash(id, 0, 202) < 0.45f || f1 > 0.26f) return 0;
            float l = 0.75f + 0.35f * std::clamp(-(dx + dy) * 2.5f, -1.0f, 1.0f);
            col = Rgb((int)(205 * l), (int)(210 * l), (int)(222 * l));
            return 1;
        }
        case E_ADV_METAL: {  // cyan veins
            float r = std::fabs(Fbm(x / 46, y / 46, 211) - 0.5f);
            float r2 = std::fabs(Fbm(x / 23, y / 23, 212) - 0.5f);
            float a = std::max(1 - r / 0.018f, (1 - r2 / 0.010f) * 0.7f);
            if (a <= 0) return 0;
            col = Rgb(110, 235, 245);
            return std::min(1.0f, a * 1.3f);
        }
        case E_RARE_EARTH: {  // violet crystals
            float dx, dy;
            Cells(x / 24, y / 24, 221, f1, f2, id, &dx, &dy);
            if (THash(id, 0, 222) < 0.55f) return 0;
            float size = 0.22f + 0.12f * THash(id, 1, 223);
            float ang = std::atan2(dy, dx) + THash(id, 2, 224) * 6.28f;
            float facet = std::cos(3 * ang);
            float rr = size * (0.75f + 0.25f * std::fabs(facet));
            if (f1 > rr) return 0;
            float l = 0.8f + 0.3f * std::sin(std::floor((ang + 3.2f) / 1.0472f) * 1.7f);
            col = Rgb(std::min(255, (int)(205 * l)), (int)(115 * l), std::min(255, (int)(245 * l)));
            return f1 > rr * 0.85f ? 0.6f : 1.0f;
        }
        case E_BASIC_ORG: {  // olive tufts
            if (Fbm(x / 28, y / 28, 231) < 0.52f) return 0;
            Cells(x / 4, y / 4, 232, f1, f2, id);
            if (THash(id, 0, 233) < 0.5f || f1 > 0.35f) return 0;
            float l = 0.8f + 0.4f * THash(id, 1, 234);
            col = Rgb((int)(160 * l), (int)(175 * l), (int)(70 * l));
            return 0.9f;
        }
        case E_COMPLEX_ORG: {  // green lichen
            float n = Fbm(x / 18, y / 18, 241);
            if (n < 0.56f) return 0;
            float sp = Fbm(x / 3, y / 3, 242, 2);
            col = Mix(Rgb(50, 160, 80), Rgb(120, 235, 130), sp);
            return std::min(1.0f, (n - 0.56f) * 12) * 0.9f;
        }
        case E_NITRATE: {  // pale yellow salt crust
            if (Fbm(x / 32, y / 32, 251) < 0.5f) return 0;
            Cells(x / 14, y / 14, 252, f1, f2, id);
            if (f2 - f1 < 0.07f) { col = Rgb(190, 160, 70); return 0.9f; }
            col = Mix(Rgb(240, 215, 120), Rgb(255, 245, 190), THash(id, 0, 253));
            return 0.75f;
        }
        case E_SILICON: {  // glassy grey-blue flakes
            float dx, dy;
            Cells(x / 12, y / 12, 261, f1, f2, id, &dx, &dy);
            if (THash(id, 0, 262) < 0.5f || f2 - f1 > 0.22f || f1 > 0.4f) return 0;
            float l = 0.85f + 0.3f * std::clamp((dx - dy) * 2.0f, -1.0f, 1.0f);
            col = Rgb(std::min(255, (int)(190 * l)), std::min(255, (int)(208 * l)), std::min(255, (int)(235 * l)));
            return 0.8f;
        }
        case E_PRECIOUS: {  // gold nuggets
            Cells(x / 7, y / 7, 271, f1, f2, id);
            if (THash(id, 0, 272) < 0.78f || f1 > 0.22f) return 0;
            col = Mix(Rgb(255, 200, 60), Rgb(255, 240, 150), 1 - f1 / 0.22f);
            return 1;
        }
        case E_RADIOACTIVE: {  // faint green glowing pits
            Cells(x / 20, y / 20, 281, f1, f2, id);
            if (THash(id, 0, 282) < 0.6f || f1 > 0.3f) return 0;
            col = Rgb(150, 255, 90);
            return 0.35f + 0.65f * (1 - f1 / 0.3f);
        }
    }
    return 0;
}
static void BuildAtlas() {
    Image img = GenImageColor(AT_SIZE, AT_SIZE, WHITE);
    Color* px = (Color*)img.data;
    for (int cell = 1; cell < TX_CELLS; cell++) {
        int ox = (cell % AT_GRID) * AT_CELL, oy = (cell / AT_GRID) * AT_CELL;
        bool fleck = cell >= TX_FLECK0 && cell < TX_FLECK0 + E_COUNT;
        for (int y = 0; y < AT_CELL; y++)
            for (int x = 0; x < AT_CELL; x++) {
                Color& c = px[(oy + y) * AT_SIZE + ox + x];
                if (fleck) {
                    Color fc = WHITE;
                    float al = FleckAt(cell - TX_FLECK0, (float)x, (float)y, fc);
                    c = al > 0 ? Color{fc.r, fc.g, fc.b, U8(al)} : Color{128, 128, 128, 0};
                } else {
                    unsigned char g = U8(CellGrey(cell, (float)x, (float)y));
                    c = Color{g, g, g, 255};
                }
            }
    }
    gAtlas = LoadTextureFromImage(img);
    UnloadImage(img);
    if (gAtlas.id == 0) return;
    GenTextureMipmaps(&gAtlas);
    SetTextureFilter(gAtlas, TEXTURE_FILTER_TRILINEAR);
    gTex = true;
}
// atlas UV of pixel (x, y) in a cell
static float AU(int cell, float x) { return ((cell % AT_GRID) * AT_CELL + x) / AT_SIZE; }
static float AV(int cell, float y) { return ((cell / AT_GRID) * AT_CELL + y) / AT_SIZE; }
static Color Lift(Color c) { return Shade(c, 1.0f / TEX_MEAN); }
// Textured quads go through RL_QUADS with the atlas bound (raylib's own pattern)
static void TexBegin(int verts) {
    rlCheckRenderBatchLimit(verts);
    rlBegin(RL_QUADS);
    rlSetTexture(gAtlas.id);
}
static void TexEnd() { rlEnd(); rlSetTexture(0); }
static void TV(Vector2 p, float u, float v) { rlTexCoord2f(u, v); rlVertex2f(p.x, p.y); }
static void TexLine(Vector2 a, Vector2 b, float w, Color col) {  // a plain line drawn with the atlas's white cell
    float dx = b.x - a.x, dy = b.y - a.y, l = std::sqrt(dx * dx + dy * dy);
    if (l < 1e-4f) return;
    float nx = -dy / l * w / 2, ny = dx / l * w / 2, u = AU(TX_WHITE, 128), v = AV(TX_WHITE, 128);
    rlColor4ub(col.r, col.g, col.b, col.a);
    TV(Vector2{a.x + nx, a.y + ny}, u, v); TV(Vector2{a.x - nx, a.y - ny}, u, v);
    TV(Vector2{b.x - nx, b.y - ny}, u, v); TV(Vector2{b.x + nx, b.y + ny}, u, v);
}

// ------------------------------------------------------------ 3D primitives
// Buildings and vehicles look more refined as they are upgraded: the level 1 colours (raw,
// weathered) shift toward clean steel by levels 4-6, white composite by 7-9 and a gold sheen
// at level 10. Set while one building or vehicle is drawn; 0 = not graded (terrain, sites).
static int gGradeLevel = 0;
static Color Grade(Color c) {
    if (gGradeLevel <= 1) return c;
    int L = gGradeLevel;
    Color tone = L >= 10 ? Color{246, 226, 168, 255} : L >= 7 ? Color{234, 240, 248, 255} : Color{188, 200, 216, 255};
    float k = std::min(0.55f, 0.065f * (L - 1));
    return Color{(unsigned char)(c.r + (tone.r - c.r) * k), (unsigned char)(c.g + (tone.g - c.g) * k), (unsigned char)(c.b + (tone.b - c.b) * k), c.a};
}
static Color Lit(Color c, float nx, float ny, float up) {
    c = Grade(c);
    // nx,ny: planar outward normal (unit); up: 0..1 for upward-facing parts
    float sx = nx * gV.c - ny * gV.s, sy = nx * gV.s + ny * gV.c;
    float f = 0.62f + 0.18f * sy - 0.16f * sx + 0.38f * up;
    return Shade(c, f);
}

// Vertical prism from a convex planar polygon (counter-clockwise on screen-down axes or not: we test both)
static void PrismTex(const Vector2* p, int n, float h0, float h1, Color col, Color topCol, float sign) {
    const float PXU = 8, ROOM = 236;  // texture pixels per world unit; usable part of a cell
    int cell = gSurf;
    float span = (h1 - h0) * PXU;
    if (span > ROOM) span = ROOM;
    float vt = 10 + std::fmod(std::fabs(h1) * PXU * 3.7f, std::max(1.0f, ROOM - span));
    TexBegin(4 * 2 * n);
    float run = 0;
    for (int i = 0; i < n; i++) {
        const Vector2& a = p[i];
        const Vector2& b = p[(i + 1) % n];
        float ex = b.x - a.x, ey = b.y - a.y, len = std::sqrt(ex * ex + ey * ey);
        if (len < 1e-4f) continue;
        float u0 = 10 + std::fmod(run * PXU, std::max(1.0f, ROOM - std::min(ROOM, len * PXU)));
        float u1 = u0 + std::min(ROOM, len * PXU);
        run += len;
        float nx = ey / len * sign, ny = -ex / len * sign;
        if (nx * gV.s + ny * gV.c <= 0) continue;  // faces away
        Color c = Lift(Lit(col, nx, ny, 0));
        rlColor4ub(c.r, c.g, c.b, c.a);
        TV(Proj(a.x, a.y, h1), AU(cell, u0), AV(cell, vt));
        TV(Proj(a.x, a.y, h0), AU(cell, u0), AV(cell, vt + span));
        TV(Proj(b.x, b.y, h0), AU(cell, u1), AV(cell, vt + span));
        TV(Proj(b.x, b.y, h1), AU(cell, u1), AV(cell, vt));
    }
    // top: planar mapping
    float mnx = 1e9f, mny = 1e9f, mxx = -1e9f, mxy = -1e9f;
    for (int i = 0; i < n; i++) { mnx = std::min(mnx, p[i].x); mxx = std::max(mxx, p[i].x); mny = std::min(mny, p[i].y); mxy = std::max(mxy, p[i].y); }
    float sc = std::min(PXU, ROOM / std::max(1e-3f, std::max(mxx - mnx, mxy - mny)));
    float ou = 10 + std::fmod(std::fabs(mnx) * 1.7f, std::max(1.0f, ROOM - (mxx - mnx) * sc));
    float ov = 10 + std::fmod(std::fabs(mny) * 1.3f, std::max(1.0f, ROOM - (mxy - mny) * sc));
    Color tc = Lift(Grade(topCol));
    rlColor4ub(tc.r, tc.g, tc.b, tc.a);
    auto tv = [&](int i) { TV(Proj(p[i].x, p[i].y, h1), AU(cell, ou + (p[i].x - mnx) * sc), AV(cell, ov + (p[i].y - mny) * sc)); };
    for (int i = 1; i + 1 < n; i++) { tv(0); tv(i); tv(i + 1); tv(i + 1); }
    TexEnd();
}
static void Prism(const Vector2* p, int n, float h0, float h1, Color col, Color topCol) {
    float area = 0;
    for (int i = 0; i < n; i++) { const Vector2& a = p[i]; const Vector2& b = p[(i + 1) % n]; area += a.x * b.y - b.x * a.y; }
    float sign = area > 0 ? 1.0f : -1.0f;
    if (gTex && gSurf >= 0) { PrismTex(p, n, h0, h1, col, topCol, sign); return; }
    for (int i = 0; i < n; i++) {
        const Vector2& a = p[i];
        const Vector2& b = p[(i + 1) % n];
        float ex = b.x - a.x, ey = b.y - a.y, len = std::sqrt(ex * ex + ey * ey);
        if (len < 1e-4f) continue;
        float nx = ey / len * sign, ny = -ex / len * sign;
        if (nx * gV.s + ny * gV.c <= 0) continue;  // faces away
        Quad(Proj(a.x, a.y, h0), Proj(b.x, b.y, h0), Proj(b.x, b.y, h1), Proj(a.x, a.y, h1), Lit(col, nx, ny, 0));
    }
    Vector2 t[40];
    n = std::min(n, 40);
    for (int i = 0; i < n; i++) t[i] = Proj(p[i].x, p[i].y, h1);
    Poly(t, n, Grade(topCol));
}

static void Cylinder(float cx, float cy, float r, float h0, float h1, Color col, Color top, int seg = 16) {
    Vector2 p[40];
    for (int i = 0; i < seg; i++) { float t = i * 2 * PI / seg; p[i] = Vector2{cx + std::cos(t) * r, cy + std::sin(t) * r}; }
    Prism(p, seg, h0, h1, col, top);
}

// Box with rounded corners, long axis along `ang` (planar)
static void RoundBox(float cx, float cy, float ang, float len, float wid, float rad, float h0, float h1, Color col, Color top) {
    Vector2 p[24];
    int n = 0;
    float c = std::cos(ang), s = std::sin(ang);
    rad = std::min(rad, std::min(len, wid) * 0.5f);
    float hx = len / 2 - rad, hy = wid / 2 - rad;
    const float corners[4][2] = {{hx, hy}, {-hx, hy}, {-hx, -hy}, {hx, -hy}};
    for (int k = 0; k < 4; k++)
        for (int j = 0; j <= 3; j++) {
            float t = (k * 90 + j * 30) * DEG2RAD;
            float lx = corners[k][0] + std::cos(t) * rad, ly = corners[k][1] + std::sin(t) * rad;
            p[n++] = Vector2{cx + lx * c - ly * s, cy + lx * s + ly * c};
        }
    Prism(p, n, h0, h1, col, top);
}

// Rounded heap with quad facets (ore piles, fill, tree tops: not built structures)
static void Heap(float cx, float cy, float r, float h0, float hgt, Color col, Color line, float lw) {
    const int SEG = 12, BANDS = 3;
    struct Facet { Vector2 v[4]; float depth; Color c; };
    Facet f[SEG * BANDS];
    int nf = 0;
    for (int b = 0; b < BANDS; b++) {
        float p0 = b * (PI / 2) / BANDS, p1 = (b + 1) * (PI / 2) / BANDS;
        float r0 = r * std::cos(p0), r1 = r * std::cos(p1), z0 = h0 + hgt * std::sin(p0), z1 = h0 + hgt * std::sin(p1);
        float off = (b % 2) * (PI / SEG);
        for (int i = 0; i < SEG; i++) {
            float t0 = i * 2 * PI / SEG + off, t1 = (i + 1) * 2 * PI / SEG + off, tm = (t0 + t1) / 2;
            Facet& F = f[nf++];
            F.v[0] = Proj(cx + std::cos(t0) * r0, cy + std::sin(t0) * r0, z0);
            F.v[1] = Proj(cx + std::cos(t1) * r0, cy + std::sin(t1) * r0, z0);
            F.v[2] = Proj(cx + std::cos(t1) * r1, cy + std::sin(t1) * r1, z1);
            F.v[3] = Proj(cx + std::cos(t0) * r1, cy + std::sin(t0) * r1, z1);
            float nx = std::cos(tm), ny = std::sin(tm);
            F.depth = DepthOf(cx + nx * r, cy + ny * r) + z0 * 0.01f;
            float up = std::sin((p0 + p1) / 2);
            F.c = Lit(col, nx * (1 - up), ny * (1 - up), up * 0.6f);
        }
    }
    std::sort(f, f + nf, [](const Facet& l, const Facet& r2) { return l.depth < r2.depth; });
    for (int i = 0; i < nf; i++) {
        Poly(f[i].v, 4, f[i].c);
        for (int k = 0; k < 4; k++) DrawLineEx(f[i].v[k], f[i].v[(k + 1) % 4], lw, line);
    }
}

// Geodesic dome: triangular panels. Three rings of 10 vertices (at 0, 30 and 60
// degrees up), each ring turned half a step from the one below, then a fan of
// triangles to the top. A colour with alpha < 255 gives a glass dome.
static void Dome(float cx, float cy, float r, float h0, float hgt, Color col, Color line, float lw) {
    const int SEG = 10, RINGS = 3;
    struct Pt { float x, y, z; };
    struct Facet { Vector2 v[3]; float depth; Color c; };
    Pt ring[RINGS][SEG];
    for (int k = 0; k < RINGS; k++) {
        float ph = k * (PI / 6), off = (k % 2) * 0.5f;
        for (int i = 0; i < SEG; i++) {
            float t = (i + off) * 2 * PI / SEG;
            ring[k][i] = Pt{cx + std::cos(t) * r * std::cos(ph), cy + std::sin(t) * r * std::cos(ph), h0 + hgt * std::sin(ph)};
        }
    }
    Pt apex{cx, cy, h0 + hgt};
    Facet f[SEG * 2 * (RINGS - 1) + SEG];
    int nf = 0;
    auto add = [&](const Pt& p0, const Pt& p1, const Pt& p2) {
        Facet& F = f[nf++];
        F.v[0] = Proj(p0.x, p0.y, p0.z); F.v[1] = Proj(p1.x, p1.y, p1.z); F.v[2] = Proj(p2.x, p2.y, p2.z);
        float mx = (p0.x + p1.x + p2.x) / 3 - cx, my = (p0.y + p1.y + p2.y) / 3 - cy;
        float mz = ((p0.z + p1.z + p2.z) / 3 - h0) / std::max(1e-3f, hgt);  // 0 at the rim .. 1 at the top
        float l = std::sqrt(mx * mx + my * my);
        float nx = l > 1e-4f ? mx / l : 0, ny = l > 1e-4f ? my / l : 0, up = std::clamp(mz, 0.0f, 1.0f);
        F.depth = DepthOf(cx + nx * r * (1 - up), cy + ny * r * (1 - up)) + up * 0.01f;
        F.c = Lit(col, nx * (1 - up), ny * (1 - up), up * 0.6f);
        F.c.a = col.a;
    };
    for (int k = 0; k + 1 < RINGS; k++) {
        const Pt* lo = ring[k];
        const Pt* hi = ring[k + 1];
        bool hiShift = (k + 1) % 2 == 1;  // upper vertex j sits between lower j and j+1 (else between j-1 and j)
        for (int j = 0; j < SEG; j++) {
            int j1 = (j + 1) % SEG;
            if (hiShift) { add(lo[j], lo[j1], hi[j]); add(hi[j], hi[j1], lo[j1]); }
            else { int jm = (j + SEG - 1) % SEG; add(lo[jm], lo[j], hi[j]); add(hi[j], hi[j1], lo[j]); }
        }
    }
    for (int j = 0; j < SEG; j++) add(ring[RINGS - 1][j], ring[RINGS - 1][(j + 1) % SEG], apex);
    std::sort(f, f + nf, [](const Facet& l, const Facet& r2) { return l.depth < r2.depth; });
    for (int i = 0; i < nf; i++) {
        Poly(f[i].v, 3, f[i].c);
        for (int k = 0; k < 3; k++) DrawLineEx(f[i].v[k], f[i].v[(k + 1) % 3], lw, line);
    }
}

// ------------------------------------------------- sealed-colony details
// The air outside is not breathable: every building people enter has an
// airlock, pressure seals and warning stripes.
static const Color HAZ_YELLOW = {236, 186, 40, 255}, HAZ_BLACK = {34, 34, 38, 255};

// Yellow/black warning stripes around a cylinder
static void HazardRing(float cx, float cy, float r, float h0, float h1, int seg = 16) {
    for (int i = 0; i < seg; i++) {
        float t0 = i * 2 * PI / seg, t1 = (i + 1) * 2 * PI / seg, tm = (t0 + t1) / 2;
        float nx = std::cos(tm), ny = std::sin(tm);
        if (nx * gV.s + ny * gV.c <= 0) continue;
        float x0 = cx + std::cos(t0) * r, y0 = cy + std::sin(t0) * r, x1 = cx + std::cos(t1) * r, y1 = cy + std::sin(t1) * r;
        Quad(Proj(x0, y0, h0), Proj(x1, y1, h0), Proj(x1, y1, h1), Proj(x0, y0, h1), Lit(i % 2 ? HAZ_BLACK : HAZ_YELLOW, nx, ny, 0));
    }
}

// A door on a vertical face. (fx, fy): middle of the face at ground level;
// (nx, ny): outward normal; w, hd: door size; h: base height. Drawn only when
// the face is turned toward the viewer.
static void SealedDoor(float fx, float fy, float nx, float ny, float w, float hd, float h, float z, bool ok = true) {
    if (nx * gV.s + ny * gV.c <= 0.05f) return;
    float tx = -ny, ty = nx;
    auto P = [&](float u, float v) { return Proj(fx + tx * u + nx * R * 0.01f, fy + ty * u + ny * R * 0.01f, h + v); };
    float fw = w * 0.5f + R * 0.035f, fh = hd + R * 0.035f;
    Quad(P(-fw, 0), P(fw, 0), P(fw, fh), P(-fw, fh), Lit(HAZ_YELLOW, nx, ny, 0));       // frame
    const int N = 6;                                                                      // black chevrons on the frame
    for (int k = 0; k < N; k += 2) {
        float u0 = -fw + 2 * fw * k / N, u1 = -fw + 2 * fw * (k + 1) / N, sk = R * 0.03f;
        Quad(P(u0, fh - R * 0.035f), P(u1, fh - R * 0.035f), P(u1 + sk, fh), P(u0 + sk, fh), HAZ_BLACK);
    }
    Quad(P(-w * 0.5f, 0), P(w * 0.5f, 0), P(w * 0.5f, hd), P(-w * 0.5f, hd), Lit(Rgb(92, 98, 110), nx, ny, 0));  // door
    DrawLineEx(P(0, 0), P(0, hd), std::max(0.6f / z, R * 0.012f), Rgb(50, 54, 62));
    Vector2 win0 = P(-w * 0.22f, hd * 0.62f), win1 = P(w * 0.22f, hd * 0.62f);         // porthole strip
    DrawLineEx(win0, win1, std::max(0.8f / z, hd * 0.14f), Rgb(120, 190, 230));
    bool blink = std::fmod((float)GetTime() + fx * 0.13f, 1.6f) < 1.2f;                  // status light
    DrawCircleV(P(fw + R * 0.05f, fh * 0.85f), std::max(0.8f / z, R * 0.035f), ok ? (blink ? Rgb(90, 240, 120) : Rgb(40, 120, 60)) : (blink ? Rgb(255, 70, 60) : Rgb(120, 40, 36)));
}

// Airlock: a small pressurised chamber sticking out of a building toward `ang`,
// with a sealed door at its outer end. (cx, cy) is where it meets the building.
static void Airlock(float cx, float cy, float ang, float h, float sz, Color col, float z, bool ok = true) {
    float c = std::cos(ang), s = std::sin(ang), len = R * 0.42f * sz, wid = R * 0.4f * sz, ht = R * 0.48f * sz;
    float mx = cx + c * len * 0.5f, my = cy + s * len * 0.5f;
    RoundBox(mx, my, ang, len, wid, R * 0.05f, h, h + ht, col, Shade(col, 1.1f));
    RoundBox(cx + c * len * 0.8f, cy + s * len * 0.8f, ang, R * 0.06f, wid * 1.08f, R * 0.03f, h, h + ht * 1.04f, Rgb(128, 132, 142), Rgb(150, 154, 164));  // seal ring
    SealedDoor(cx + c * (len * 0.84f + R * 0.035f), cy + s * (len * 0.84f + R * 0.035f), c, s, wid * 0.62f, ht * 0.78f, h, z, ok);
}

// Pressure seal rings on a connecting tube (from a to b)
static void TubeSeals(float ax, float ay, float bx, float by, float wid, float h0, float h1) {
    float ang = std::atan2(by - ay, bx - ax);
    for (float t : {0.2f, 0.8f}) {
        float x = ax + (bx - ax) * t, y = ay + (by - ay) * t;
        RoundBox(x, y, ang, R * 0.06f, wid * 1.1f, R * 0.03f, h0, h1 + R * 0.03f, Rgb(138, 142, 152), Rgb(160, 164, 174));
    }
}

// Air scrubber: a squat filter unit with a fan grille and a hazard band
static void Scrubber(float cx, float cy, float h, float z) {
    Cylinder(cx, cy, R * 0.2f, h, h + R * 0.3f, Rgb(150, 156, 166), Rgb(110, 116, 126), 10);
    HazardRing(cx, cy, R * 0.205f, h + R * 0.04f, h + R * 0.1f, 10);
    Vector2 c = Proj(cx, cy, h + R * 0.3f);
    float rr = R * 0.15f, spin = (float)GetTime() * 5 + cx;
    for (int k = 0; k < 3; k++) {
        float an = spin + k * 2 * PI / 3;
        DrawLineEx(c, Vector2{c.x + std::cos(an) * rr, c.y + std::sin(an) * rr * ISO}, std::max(0.7f / z, R * 0.03f), Rgb(60, 64, 72));
    }
}

static void Line3(float x0, float y0, float h0, float x1, float y1, float h1, float w, Color c);
// ------------------------------------------------- lived-in details
// Small things that show people live and work here: windows that light up at
// night, rooftop air units, dishes, crates, pipes, floodlights and suited workers.
static float gSun = 1;  // 0 at night .. 1 at noon, set each frame (window lights)
static Color WindowCol(bool used) {
    if (!used) return Rgb(44, 52, 64);
    float n = 1 - std::min(1.0f, gSun * 2.5f);  // 1 at night
    return Mix(Rgb(126, 168, 198), Rgb(255, 212, 128), 0.3f + 0.7f * n);
}
// Rows of small windows on the visible sides of a box placed like RoundBox
static void BoxWindows(float cx, float cy, float ang, float len, float wid, float h0, float hw, float spacing, Color col, float z) {
    float c = std::cos(ang), s = std::sin(ang);
    for (int k = 0; k < 4; k++) {
        float nx = k == 0 ? c : k == 1 ? -s : k == 2 ? -c : s, ny = k == 0 ? s : k == 1 ? c : k == 2 ? -s : -c;
        if (nx * gV.s + ny * gV.c <= 0.08f) continue;
        float off = (k % 2 == 0 ? len : wid) * 0.5f + R * 0.008f, fw = (k % 2 == 0 ? wid : len) * 0.78f;
        int n = std::max(1, (int)(fw / spacing));
        float tx = -ny, ty = nx, ww = std::min(spacing * 0.32f, fw / n * 0.35f);
        for (int i = 0; i < n; i++) {
            float u = -fw / 2 + (i + 0.5f) * fw / n;
            float bx = cx + nx * off + tx * u, by = cy + ny * off + ty * u;
            Vector2 q0 = Proj(bx - tx * ww, by - ty * ww, h0), q1 = Proj(bx + tx * ww, by + ty * ww, h0);
            Vector2 q2 = Proj(bx + tx * ww, by + ty * ww, h0 + hw), q3 = Proj(bx - tx * ww, by - ty * ww, h0 + hw);
            Quad(q0, q1, q2, q3, col);
            DrawLineEx(q0, q1, std::max(0.5f / z, R * 0.012f), Rgb(70, 74, 84));  // sill
        }
    }
}
// Round windows around the visible side of a cylinder or dome base
static void Portholes(float cx, float cy, float r, float hh, int n, float size, Color col, float z) {
    for (int i = 0; i < n; i++) {
        float an = (i + 0.5f) * 2 * PI / n, nx = std::cos(an), ny = std::sin(an);
        if (nx * gV.s + ny * gV.c <= 0.25f) continue;
        Vector2 p = Proj(cx + nx * r * 1.01f, cy + ny * r * 1.01f, hh);
        DrawCircleV(p, std::max(0.8f / z, size * 1.25f), Rgb(80, 84, 94));
        DrawCircleV(p, std::max(0.6f / z, size), col);
    }
}
// Vertical mullions across a glazed band of a cylinder, so it reads as separate windows
static void Mullions(float cx, float cy, float r, float h0, float h1, int n, float z) {
    for (int i = 0; i < n; i++) {
        float an = i * 2 * PI / n, nx = std::cos(an), ny = std::sin(an);
        if (nx * gV.s + ny * gV.c <= 0.1f) continue;
        DrawLineEx(Proj(cx + nx * r * 1.02f, cy + ny * r * 1.02f, h0), Proj(cx + nx * r * 1.02f, cy + ny * r * 1.02f, h1), std::max(0.6f / z, R * 0.025f), Rgb(96, 100, 110));
    }
}
// Rooftop air handler: a small box with a turning fan
static void RoofUnit(float cx, float cy, float ang, float h, float z) {
    RoundBox(cx, cy, ang, R * 0.26f, R * 0.2f, R * 0.03f, h, h + R * 0.12f, Rgb(172, 176, 184), Rgb(196, 200, 206));
    Vector2 c = Proj(cx, cy, h + R * 0.12f);
    DrawEllipse((int)c.x, (int)c.y, R * 0.065f, R * 0.065f * ISO, Rgb(64, 68, 76));
    float sp = (float)GetTime() * 6 + cx;
    DrawLineEx(Vector2{c.x - std::cos(sp) * R * 0.06f, c.y - std::sin(sp) * R * 0.06f * ISO}, Vector2{c.x + std::cos(sp) * R * 0.06f, c.y + std::sin(sp) * R * 0.06f * ISO}, std::max(0.5f / z, R * 0.015f), Rgb(150, 154, 162));
}
// Satellite dish on a short post, aimed at `aim` (radians)
static void Dish(float cx, float cy, float h, float r, float aim, float z) {
    float top = h + R * 0.25f;
    Line3(cx, cy, h, cx, cy, top, std::max(0.8f / z, R * 0.03f), Rgb(120, 124, 132));
    const float el = 0.75f;
    float ux = -std::sin(aim), uy = std::cos(aim);
    float vx = -std::cos(aim) * std::sin(el), vy = -std::sin(aim) * std::sin(el), vz = std::cos(el);
    float nx = std::cos(aim) * std::cos(el), ny = std::sin(aim) * std::cos(el), nz = std::sin(el);
    Vector2 q[12];
    for (int k = 0; k < 12; k++) {
        float t = k * 2 * PI / 12;
        q[k] = Proj(cx + r * (std::cos(t) * ux + std::sin(t) * vx), cy + r * (std::cos(t) * uy + std::sin(t) * vy), top + r * std::sin(t) * vz);
    }
    bool facing = nx * gV.s + ny * gV.c > 0 || nz > 0.6f;
    Poly(q, 12, facing ? Rgb(222, 224, 228) : Rgb(150, 154, 162));
    for (int k = 0; k < 12; k++) DrawLineEx(q[k], q[(k + 1) % 12], std::max(0.5f / z, R * 0.012f), Rgb(110, 114, 122));
    Line3(cx, cy, top, cx + nx * r * 0.8f, cy + ny * r * 0.8f, top + nz * r * 0.8f, std::max(0.5f / z, R * 0.015f), Rgb(90, 94, 102));
}
// A small stack of supply crates and a barrel
static void Crates(float cx, float cy, float ang, float h, int seed, float z) {
    static const Color COL[4] = {{190, 150, 90, 255}, {90, 130, 170, 255}, {170, 80, 60, 255}, {120, 150, 90, 255}};
    Color c1 = COL[seed & 3], c2 = COL[(seed >> 2) & 3];
    float c = std::cos(ang), s = std::sin(ang), cs = R * 0.17f;
    RoundBox(cx, cy, ang, cs, cs, R * 0.015f, h, h + cs * 0.9f, c1, Shade(c1, 1.2f));
    RoundBox(cx + c * cs * 1.1f, cy + s * cs * 1.1f, ang + 0.2f, cs, cs, R * 0.015f, h, h + cs * 0.9f, c2, Shade(c2, 1.2f));
    RoundBox(cx + c * cs * 0.5f, cy + s * cs * 0.5f, ang - 0.1f, cs * 0.9f, cs * 0.9f, R * 0.015f, h + cs * 0.9f, h + cs * 1.7f, c2, Shade(c2, 1.25f));
    float bx = cx - s * cs * 1.1f, by = cy + c * cs * 1.1f;
    Cylinder(bx, by, R * 0.06f, h, h + R * 0.16f, Rgb(200, 120, 40), Rgb(220, 140, 60), 8);
    (void)z;
}
// Floodlight mast: lights the ground around it at night
static void LightMast(float cx, float cy, float h, float ht, float z) {
    bool night = gSun < 0.25f;
    if (night) {
        Vector2 g = Proj(cx, cy, h);
        DrawEllipse((int)g.x, (int)g.y, R * 1.1f, R * 1.1f * ISO, Rgb(255, 236, 190, 26));
        DrawEllipse((int)g.x, (int)g.y, R * 0.6f, R * 0.6f * ISO, Rgb(255, 236, 190, 26));
    }
    Line3(cx, cy, h, cx, cy, h + ht, std::max(0.8f / z, R * 0.035f), Rgb(110, 114, 122));
    Vector2 l = Proj(cx, cy, h + ht);
    DrawRectangleV(Vector2{l.x - R * 0.09f, l.y - R * 0.035f}, Vector2{R * 0.18f, R * 0.06f}, Rgb(70, 74, 82));
    DrawCircleV(l, std::max(0.8f / z, R * 0.035f), night ? Rgb(255, 246, 210) : Rgb(200, 204, 210));
    if (night) DrawCircleV(l, R * 0.18f, Rgb(255, 240, 200, 50));
}
// Pipe along the ground with supports, from (x0, y0) to (x1, y1)
static void PipeRun(float x0, float y0, float x1, float y1, float h, Color col, float z) {
    float w = std::max(0.8f / z, R * 0.06f);
    float l = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
    int n = std::max(1, (int)(l / (R * 0.4f)));
    for (int k = 0; k <= n; k++) {
        float t = (float)k / n, x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t;
        Line3(x, y, h - R * 0.12f, x, y, h, std::max(0.5f / z, R * 0.02f), Rgb(80, 84, 92));
    }
    Line3(x0, y0, h, x1, y1, h, w, col);
}
// A worker in a pressure suit, pacing between two points (phase: any number)
static void Worker(float ax, float ay, float bx, float by, float h, float phase, float z) {
    float t = (float)GetTime() * 0.25f + phase, f = std::fmod(t, 2.0f);
    float k = f < 1 ? f : 2 - f;  // back and forth
    k = k * k * (3 - 2 * k);
    float x = ax + (bx - ax) * k, y = ay + (by - ay) * k;
    float step = std::sin((float)GetTime() * 9 + phase * 5) * R * 0.035f;
    float lw = std::max(0.9f / z, R * 0.045f);
    Vector2 foot = Proj(x, y, h), hip = Proj(x, y, h + R * 0.12f), neck = Proj(x, y, h + R * 0.24f), head = Proj(x, y, h + R * 0.3f);
    DrawEllipse((int)foot.x, (int)foot.y, R * 0.07f, R * 0.07f * ISO, Rgb(0, 0, 0, 60));
    DrawLineEx(Vector2{hip.x - R * 0.025f, hip.y}, Vector2{foot.x - R * 0.025f + step, foot.y}, lw, Rgb(210, 212, 216));
    DrawLineEx(Vector2{hip.x + R * 0.025f, hip.y}, Vector2{foot.x + R * 0.025f - step, foot.y}, lw, Rgb(196, 198, 204));
    DrawLineEx(hip, neck, lw * 1.6f, Rgb(232, 234, 238));
    DrawLineEx(Vector2{hip.x + R * 0.035f, hip.y - R * 0.03f}, Vector2{neck.x + R * 0.035f, neck.y + R * 0.01f}, lw * 1.1f, Rgb(150, 154, 164));  // air pack
    DrawCircleV(head, std::max(1.0f / z, R * 0.055f), Rgb(240, 240, 244));
    DrawCircleV(Vector2{head.x - R * 0.012f, head.y + R * 0.008f}, std::max(0.6f / z, R * 0.032f), Rgb(230, 140, 40));  // visor
}
// Point near a tile on the side toward the viewer, so things placed there are drawn in front
static void NearSide(float px, float py, float d, float side, float& ox, float& oy) {
    ox = px + gV.s * d + gV.c * side;
    oy = py + gV.c * d - gV.s * side;
}

static void Line3(float x0, float y0, float h0, float x1, float y1, float h1, float w, Color c) {
    DrawLineEx(Proj(x0, y0, h0), Proj(x1, y1, h1), w, c);
    DrawCircleV(Proj(x1, y1, h1), w * 0.5f, c);
}

// ------------------------------------------------------------- tile colours
// Height colour mode: one colour per height, alternating light/dark bands, so
// every layer can be told apart and counted (green lowlands to white peaks).
static Color HeightColor(const Map& m, int z) {  // z = layer index (surface tile = height - 1)
    static const Color STOP[6] = {{36, 70, 96, 255}, {52, 128, 100, 255}, {128, 170, 76, 255},
                                  {214, 190, 92, 255}, {196, 120, 72, 255}, {238, 236, 240, 255}};
    float t = std::clamp((float)(z + 1 - m.minH) / std::max(1, m.maxH - m.minH), 0.0f, 1.0f) * 5;
    int i = std::min(4, (int)t);
    Color c = Mix(STOP[i], STOP[i + 1], t - i);
    return (z & 1) ? Shade(c, 0.84f) : c;
}

static void RebuildCache(App& a) {
    const Map& m = a.map;
    a.topCol.resize((size_t)m.W * m.H);
    a.topTex.assign((size_t)m.W * m.H, 255);
    a.topFleck.assign((size_t)m.W * m.H, 0);
    float span = (float)std::max(1, m.maxH - m.minH);
    for (int y = 0; y < m.H; y++)
        for (int x = 0; x < m.W; x++) {
            int s = m.Top(x, y);
            int z = a.mode == VIEW_SURFACE ? s - 1 : a.layer;
            Color c;
            if (z < 0) c = Rgb(12, 12, 16);
            else {
                const Voxel& v = m.At(x, y, z);
                if (v.mat == M_EMPTY) c = Rgb(22, 24, 33);
                else if (a.overlay >= 0) {
                    float val = a.overlay < E_COUNT ? v.pm[a.overlay] : (float)v.WaterPm();
                    if (!v.Harvestable()) val *= 0.4f;
                    float lo = a.minPm[a.overlay], hi = a.maxPm[a.overlay];
                    float t = std::sqrt(std::clamp((val - lo) / (hi - lo), 0.0f, 1.0f));
                    c = Mix(Rgb(22, 24, 32), COMP_COL[a.overlay], t);
                } else if (a.heightCol && a.mode == VIEW_SURFACE && v.mat != M_WATER) {
                    c = HeightColor(m, z);
                } else c = VoxColor(m, v, x, y, z);
                size_t ti = (size_t)y * m.W + x;
                if (a.overlay < 0 && v.mat != M_EMPTY) {
                    a.topTex[ti] = v.mat == M_ICE ? TX_ICE : v.mat == M_WATER ? TX_WATER : v.mat == M_BEDROCK ? TX_BEDROCK : TX_GROUND_AST + m.body;
                    if (v.mat == M_GROUND && !a.heightCol) {  // the two richest elements (for this map) show as specks
                        float best[2] = {0, 0}; int be[2] = {-1, -1};
                        for (int e = 0; e < E_COUNT; e++) {
                            float t = (v.pm[e] - a.minPm[e]) / std::max(1.0f, a.maxPm[e] - a.minPm[e]);
                            if (t > best[0]) { best[1] = best[0]; be[1] = be[0]; best[0] = t; be[0] = e; }
                            else if (t > best[1]) { best[1] = t; be[1] = e; }
                        }
                        uint32_t pk = 0;
                        for (int k = 0; k < 2; k++) {
                            if (be[k] < 0 || best[k] < 0.3f) continue;
                            int al = (int)(std::min(1.0f, (best[k] - 0.3f) / 0.5f) * (k == 0 ? 240 : 190));
                            pk |= (uint32_t)((be[k] + 1) | (al << 8)) << (16 * k);
                        }
                        a.topFleck[ti] = pk;
                    }
                }
                if (a.mode == VIEW_SURFACE && a.playing) {
                    int b = a.game.occ[(size_t)y * m.W + x];
                    if (b >= 0) { c = PadColor(a.game.buildings[b].type); a.topTex[ti] = TX_PAD; a.topFleck[ti] = 0; }
                }
                if (a.mode == VIEW_SURFACE && !(a.heightCol && v.mat != M_WATER)) {
                    float hf = 0.80f + 0.32f * (s - m.minH) / span;
                    if (v.mat == M_WATER) {
                        int depth = 0;
                        for (int k = z; k >= 0 && m.At(x, y, k).mat == M_WATER; k--) depth++;
                        hf = std::max(0.55f, 1.05f - depth * 0.05f);
                    }
                    c = Shade(c, hf);
                }
            }
            a.topCol[(size_t)y * m.W + x] = c;
        }
    a.cacheDirty = false;
}

// -------------------------------------------------------------- the terrain
static void DrawRoadOnTile(const App& a, int x, int y, Vector2 c, float z) {
    const Map& m = a.map;
    const Game& g = a.game;
    Color asphalt = Rgb(54, 56, 62), stripe = Rgb(235, 200, 90);
    float w = R * 0.55f;
    int links = 0;
    for (int i = 0; i < 6; i++) {
        int nx, ny;
        if (!EdgeNeighbour(m, x, y, i, nx, ny) || !g.road[(size_t)ny * m.W + nx]) continue;
        bool ok = std::abs(m.Top(nx, ny) - m.Top(x, y)) <= CLIMB_ROAD;
        Vector2 e = EdgeMid(c, i);
        DrawLineEx(c, e, w, ok ? asphalt : Rgb(150, 50, 45));
        int drop = m.Top(x, y) - m.Top(nx, ny);
        if (drop > 0 && ok && gWallVis[i]) {  // ramp down the cliff face to the lower road tile
            Vector2 e2 = {e.x, e.y + drop * ESTEP};
            DrawLineEx(e, e2, w, Shade(asphalt, 0.8f));
            DrawCircleV(e2, w / 2, asphalt);
        }
        DrawCircleV(e, w / 2, ok ? asphalt : Rgb(150, 50, 45));
        if (R * z > 9) DrawLineEx(c, EdgeMid(c, i, 0.85f), std::max(1.0f / z, R * 0.06f), stripe);
        links++;
    }
    DrawCircleV(c, w / 2 * (links ? 1.0f : 1.25f), asphalt);
}

// Pipeline: grey pipe to each neighbouring pipe, pump or tank tile. Hidden under roads.
static void DrawPipeOnTile(const App& a, int x, int y, Vector2 c, float z) {
    const Map& m = a.map;
    const Game& g = a.game;
    Color pipeCol = Rgb(150, 162, 176), dark = Rgb(70, 78, 90), water = Rgb(70, 150, 235);
    float w = R * 0.26f, lift = R * 0.12f;
    Vector2 cc = {c.x, c.y - lift};
    for (int i = 0; i < 6; i++) {
        int nx, ny;
        if (!EdgeNeighbour(m, x, y, i, nx, ny)) continue;
        int ni = ny * m.W + nx;
        int ob = g.occ[ni];
        bool link = g.pipe[ni] || (ob >= 0 && (IsWaterSource(g.buildings[ob].type) || g.buildings[ob].type == B_TANK || g.buildings[ob].type == B_GREENHOUSE || g.buildings[ob].type == B_QUARTERS));
        if (!link) continue;
        Vector2 e = EdgeMid(c, i);
        e.y -= lift;
        int drop = m.Top(x, y) - m.Top(nx, ny);
        DrawLineEx(cc, e, w + 2 / z, dark);
        DrawLineEx(cc, e, w, pipeCol);
        if (drop > 0 && gWallVis[i]) {
            Vector2 e2 = {e.x, e.y + drop * ESTEP};
            DrawLineEx(e, e2, w + 2 / z, dark);
            DrawLineEx(e, e2, w, pipeCol);
        }
        if (R * z > 9) DrawLineEx(cc, e, std::max(0.8f / z, w * 0.25f), water);
    }
    DrawCircleV(cc, w * 0.75f, dark);
    DrawCircleV(cc, w * 0.6f, pipeCol);
}

// One terrain tile with textures: cliff walls (one band per layer when close), the top,
// up to two element speck layers and the grid line
static const float HEX_UX[6] = {0.0f, 0.8660254f, 0.8660254f, 0.0f, -0.8660254f, -0.8660254f};
static const float HEX_UY[6] = {-1.0f, -0.5f, 0.5f, 1.0f, 0.5f, -0.5f};
static void DrawTexturedTile(const App& a, int x, int y, int s, Vector2 c, Color col, int tcell, int lod, bool surface) {
    const Map& m = a.map;
    const float TP = 4;  // texture pixels per world unit on terrain
    int idx = y * m.W + x;
    if (surface) {
        for (int i = 0; i < 6; i++) {
            if (!gWallVis[i]) continue;
            int nx, ny;
            int sn = EdgeNeighbour(m, x, y, i, nx, ny) ? m.Top(nx, ny) : 0;
            if (sn >= s) continue;
            int j = (i + 1) % 6;
            Vector2 a0 = {c.x + gCX[i], c.y + gCY[i]}, b0 = {c.x + gCX[j], c.y + gCY[j]};
            float f = gWallShade[i];
            float u0 = 12 + THash(x * 6 + i, y, 5) * 160, u1 = u0 + R * TP;
            if (lod == 1 || a.overlay >= 0) {
                float wh = (s - sn) * ESTEP;
                float vspan = std::min(230.0f, wh * TP);
                Color lc = Lift(Shade(col, f));
                int cell = tcell == TX_PAD || tcell == TX_WATER ? TX_GROUND_AST + m.body : tcell;
                TexBegin(4);
                rlColor4ub(lc.r, lc.g, lc.b, lc.a);
                TV(a0, AU(cell, u0), AV(cell, 12)); TV(Vector2{a0.x, a0.y + wh}, AU(cell, u0), AV(cell, 12 + vspan));
                TV(Vector2{b0.x, b0.y + wh}, AU(cell, u1), AV(cell, 12 + vspan)); TV(b0, AU(cell, u1), AV(cell, 12));
                TexEnd();
                continue;
            }
            int bands = std::min(s - sn, 60);
            TexBegin(8 * bands);
            for (int z = s - 1; z >= s - bands; z--) {
                float t0 = (s - 1 - z) * ESTEP, t1 = t0 + ESTEP;
                const Voxel& v = m.At(x, y, z);
                Color lc;
                if (a.heightCol && v.mat != M_WATER) lc = Shade(HeightColor(m, z), f);
                else lc = Shade(VoxColor(m, v, x, y, z), f * ((z & 1) ? 0.86f : 1.0f));
                lc = Lift(lc);
                int cell = v.mat == M_ICE ? TX_ICE : v.mat == M_WATER ? TX_WATER : v.mat == M_BEDROCK ? TX_BEDROCK : TX_GROUND_AST + m.body;
                float vv = 12 + std::fmod(z * ESTEP * TP + THash(x, y * 6 + i, 6) * 90, 200);
                float vb = vv + ESTEP * TP;
                rlColor4ub(lc.r, lc.g, lc.b, lc.a);
                TV(Vector2{a0.x, a0.y + t0}, AU(cell, u0), AV(cell, vv)); TV(Vector2{a0.x, a0.y + t1}, AU(cell, u0), AV(cell, vb));
                TV(Vector2{b0.x, b0.y + t1}, AU(cell, u1), AV(cell, vb)); TV(Vector2{b0.x, b0.y + t0}, AU(cell, u1), AV(cell, vv));
                if (z < s - 1) TexLine(Vector2{a0.x, a0.y + t0}, Vector2{b0.x, b0.y + t0}, 1.0f / a.cam.zoom, Rgb(0, 0, 0, 60));
            }
            TexEnd();
        }
    }
    TexBegin(8 * 3 + 4 * 6);
    // the top
    auto hexTop = [&](int cell, float cu, float cv, Color k) {
        Vector2 v[6]; float uu[6], vv[6];
        for (int i = 0; i < 6; i++) {
            v[i] = Vector2{c.x + gCX[i], c.y + gCY[i]};
            uu[i] = AU(cell, cu + HEX_UX[i] * R * TP); vv[i] = AV(cell, cv + HEX_UY[i] * R * TP);
        }
        rlColor4ub(k.r, k.g, k.b, k.a);
        TV(v[0], uu[0], vv[0]); TV(v[1], uu[1], vv[1]); TV(v[2], uu[2], vv[2]); TV(v[3], uu[3], vv[3]);
        TV(v[0], uu[0], vv[0]); TV(v[3], uu[3], vv[3]); TV(v[4], uu[4], vv[4]); TV(v[5], uu[5], vv[5]);
    };
    float cu = 128 + (THash(x, y, 1) - 0.5f) * 120, cv = 128 + (THash(x, y, 2) - 0.5f) * 120;
    if (tcell == TX_WATER) {  // drifting ripples
        float t = (float)GetTime();
        cu = 128 + (THash(x, y, 1) - 0.5f) * 20 + 40 * std::sin(t * 0.25f + x * 0.4f);
        cv = 128 + (THash(x, y, 2) - 0.5f) * 20 + 40 * std::cos(t * 0.21f + y * 0.4f);
    }
    if (tcell == TX_PAD) { cu = 128 + (x % 2) * 8; cv = 128 + (y % 2) * 8; }
    hexTop(tcell, cu, cv, Lift(col));
    uint32_t fl = lod == 2 ? a.topFleck[idx] : 0;
    for (int k = 0; k < 2 && fl; k++) {
        uint32_t f = (fl >> (16 * k)) & 0xffff;
        if (!f) continue;
        int e = (int)(f & 0xff) - 1, al = (int)(f >> 8);
        hexTop(TX_FLECK0 + e, 128 + (THash(x, y, 3 + k * 2) - 0.5f) * 120, 128 + (THash(x, y, 4 + k * 2) - 0.5f) * 120, Rgb(235, 235, 235, al));
    }
    if (lod == 2 && a.grid)
        for (int i = 0; i < 6; i++) {
            int j = (i + 1) % 6;
            TexLine(Vector2{c.x + gCX[i], c.y + gCY[i]}, Vector2{c.x + gCX[j], c.y + gCY[j]}, 1.0f / a.cam.zoom, Rgb(0, 0, 0, 40));
        }
    TexEnd();
}

static void DrawMap(App& a, Rectangle view) {
    const Map& m = a.map;
    if (a.cacheDirty) RebuildCache(a);
    if (a.order.size() != (size_t)m.W * m.H || a.orderAngle != a.angle || a.orderW != m.W) RebuildOrder(a);
    PrepareHex();
    bool surface = a.mode == VIEW_SURFACE;
    Vector2 w0 = GetScreenToWorld2D(Vector2{view.x, view.y}, a.cam);
    Vector2 w1 = GetScreenToWorld2D(Vector2{view.x + view.width, view.y + view.height}, a.cam);
    float sr = R * a.cam.zoom;
    int lod = sr < 3.5f ? 0 : sr < 9 ? 1 : 2;
    float wallMax = surface ? m.maxH * ESTEP : 0;

    for (int idx : a.order) {
        int x = idx % m.W, y = idx / m.W;
        int s = m.Top(x, y);
        Vector2 c = Proj(PlanX(x, y), PlanY(y), ElevPx(a, s));
        if (c.x < w0.x - R * 1.2f || c.x > w1.x + R * 1.2f || c.y < w0.y - R - wallMax || c.y > w1.y + R) continue;
        Color col = a.topCol[idx];
        if (lod == 0) {
            float hw = COLW * 0.55f, hh = R * ISO * 0.95f;
            Quad(Vector2{c.x - hw, c.y - hh}, Vector2{c.x - hw, c.y + hh}, Vector2{c.x + hw, c.y + hh}, Vector2{c.x + hw, c.y - hh}, col);
            if (surface) {
                int low = s;
                for (int i = 0; i < 6; i++) {
                    if (!gWallVis[i]) continue;
                    int nx, ny;
                    low = std::min(low, EdgeNeighbour(m, x, y, i, nx, ny) ? m.Top(nx, ny) : 0);
                }
                if (low < s) {
                    float wh = (s - low) * ESTEP;
                    Quad(Vector2{c.x - hw, c.y + hh}, Vector2{c.x - hw, c.y + hh + wh}, Vector2{c.x + hw, c.y + hh + wh}, Vector2{c.x + hw, c.y + hh}, Shade(col, 0.62f));
                }
            }
            continue;
        }
        int tcell = gTex ? a.topTex[idx] : 255;
        if (tcell != 255) {  // textured tile: walls, top, specks and grid in one batch
            DrawTexturedTile(a, x, y, s, c, col, tcell, lod, surface);
        } else if (surface) {
            for (int i = 0; i < 6; i++) {
                if (!gWallVis[i]) continue;
                int nx, ny;
                int sn = EdgeNeighbour(m, x, y, i, nx, ny) ? m.Top(nx, ny) : 0;
                if (sn >= s) continue;
                int j = (i + 1) % 6;
                Vector2 a0 = {c.x + gCX[i], c.y + gCY[i]}, b0 = {c.x + gCX[j], c.y + gCY[j]};
                float f = gWallShade[i];
                if (lod == 1 || a.overlay >= 0) {
                    float wh = (s - sn) * ESTEP;
                    Quad(a0, Vector2{a0.x, a0.y + wh}, Vector2{b0.x, b0.y + wh}, b0, Shade(col, f));
                } else {
                    // one band per layer: alternating light/dark stripes plus a thin line
                    // between layers, so the height of a cliff can be counted
                    float lw = 1.0f / a.cam.zoom;
                    for (int z = s - 1; z >= sn; z--) {
                        float t0 = (s - 1 - z) * ESTEP, t1 = t0 + ESTEP;
                        const Voxel& v = m.At(x, y, z);
                        Color lc;
                        if (a.heightCol && v.mat != M_WATER) lc = Shade(HeightColor(m, z), f);
                        else lc = Shade(VoxColor(m, v, x, y, z), f * ((z & 1) ? 0.86f : 1.0f));
                        Quad(Vector2{a0.x, a0.y + t0}, Vector2{a0.x, a0.y + t1}, Vector2{b0.x, b0.y + t1}, Vector2{b0.x, b0.y + t0}, lc);
                        if (z < s - 1) DrawLineEx(Vector2{a0.x, a0.y + t0}, Vector2{b0.x, b0.y + t0}, lw, Rgb(0, 0, 0, 70));
                    }
                }
            }
        }
        if (tcell == 255) {
            HexTopAt(c, col);
            if (lod == 2 && a.grid) HexOutlineAt(c, Rgb(0, 0, 0, 40), 1.0f / a.cam.zoom);
        }
        if (surface && a.heightCol) {  // contour lines where the height changes
            for (int i = 0; i < 6; i++) {
                int nx, ny;
                if (!EdgeNeighbour(m, x, y, i, nx, ny)) continue;
                int d = s - m.Top(nx, ny);
                if (d <= 0) continue;  // drawn by the lower side's higher neighbour only
                int j = (i + 1) % 6;
                float lw = std::max(1.0f / a.cam.zoom, R * (d > 1 ? 0.12f : 0.06f));
                DrawLineEx(Vector2{c.x + gCX[i], c.y + gCY[i]}, Vector2{c.x + gCX[j], c.y + gCY[j]}, lw, Rgb(16, 18, 24, 200));
            }
        }
        if (a.playing && surface) {
            int b = a.game.occ[idx];
            if (b >= 0) {  // bright border around each building's footprint
                Color edge = EdgeColor(a.game.buildings[b].type);
                if (b == a.selBld || (a.selUnit >= 0 && a.game.units[a.selUnit].pref == b)) edge = UI_ACCENT;
                for (int i = 0; i < 6; i++) {
                    int nx, ny;
                    if (EdgeNeighbour(m, x, y, i, nx, ny) && a.game.occ[(size_t)ny * m.W + nx] == b) continue;
                    int j = (i + 1) % 6;
                    DrawLineEx(Vector2{c.x + gCX[i] * 0.92f, c.y + gCY[i] * 0.92f}, Vector2{c.x + gCX[j] * 0.92f, c.y + gCY[j] * 0.92f},
                               std::max(1.5f / a.cam.zoom, R * 0.12f), edge);
                }
            } else if (lod >= 1) {
                bool pipesUp = a.showPipes || a.tool == TOOL_PIPE;  // pipelines drawn over roads
                if (a.game.pipe[idx] && !pipesUp) DrawPipeOnTile(a, x, y, c, a.cam.zoom);
                if (a.game.road[idx]) DrawRoadOnTile(a, x, y, c, a.cam.zoom);
                if (a.game.pipe[idx] && pipesUp) {
                    if (a.game.road[idx]) HexTopAt(c, Rgb(10, 12, 18, 90));  // dim the road under it
                    DrawPipeOnTile(a, x, y, c, a.cam.zoom);
                }
                uint8_t sm = a.game.siteMask[idx];
                if (sm & (SM_ROAD | SM_PIPE)) {  // road or pipeline being built: dashed outline, fills as it goes
                    int si = a.game.SiteAt(x, y, sm & SM_ROAD ? SM_ROAD : SM_PIPE);
                    float done = si >= 0 ? a.game.sites[si].Done() : 0;
                    bool active = si >= 0 && a.game.sites[si].active;
                    Color col = sm & SM_ROAD ? Rgb(240, 180, 60) : Rgb(120, 190, 250);
                    DrawCircleV(Vector2{c.x, c.y}, R * 0.42f, Rgb(20, 22, 30, 150));
                    if (done > 0) DrawCircleSector(Vector2{c.x, c.y}, R * 0.42f, -90, -90 + 360 * done, 16, Fade(col, 0.85f));
                    for (int i = 0; i < 6; i += 2) {
                        int j = (i + 1) % 6;
                        DrawLineEx(Vector2{c.x + gCX[i] * 0.8f, c.y + gCY[i] * 0.8f}, Vector2{c.x + gCX[j] * 0.8f, c.y + gCY[j] * 0.8f},
                                   std::max(1.2f / a.cam.zoom, R * 0.08f), active ? col : Fade(col, 0.5f));
                    }
                }
            }
        }
    }
    if (a.selX >= 0 && a.selUnit < 0 && a.selBld < 0) HexOutlineAt(TileTop(a, a.selX, a.selY), UI_ACCENT, std::max(2.0f / a.cam.zoom, 1.0f));
}

static void FitCamera(App& a) {
    SetView(a);
    Rectangle v = ViewRect();
    const Map& m = a.map;
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (int cy : {0, m.H - 1})
        for (int cx : {0, m.W - 1})
            for (float h : {0.0f, (float)(m.maxH - m.minH) * ESTEP, -(float)m.minH * ESTEP}) {
                Vector2 p = Proj(PlanX(cx, cy), PlanY(cy), h);
                minx = std::min(minx, p.x); maxx = std::max(maxx, p.x);
                miny = std::min(miny, p.y); maxy = std::max(maxy, p.y);
            }
    float w = maxx - minx + 2 * R, h = maxy - miny + 2 * R;
    a.cam.zoom = std::min(v.width / w, v.height / h) * 0.95f;
    a.cam.offset = Vector2{v.x + v.width / 2, v.y + v.height / 2};
    a.cam.target = Vector2{(minx + maxx) / 2, (miny + maxy) / 2};
    a.cam.rotation = 0;
}

// Rotate the view, keeping the ground point at the screen centre in place.
static void Rotate(App& a, float dAng) {
    Rectangle v = ViewRect();
    Vector2 sc = {v.x + v.width / 2, v.y + v.height / 2};
    SetView(a);
    float hMid = (a.map.maxH - a.map.minH) * ESTEP * 0.5f;
    Vector2 ground = Unproj(GetScreenToWorld2D(sc, a.cam), a.mode == VIEW_SURFACE ? hMid : 0);
    a.angle = std::fmod(a.angle + dAng + 4 * PI, 2 * PI);
    a.angle = (float)(std::lround(a.angle / (PI / 6)) % 12) * (PI / 6);  // stay on the 12 sprite angles
    SetView(a);
    a.cam.offset = sc;
    a.cam.target = Proj(ground.x, ground.y, a.mode == VIEW_SURFACE ? hMid : 0);
}

// Find the tile under a world position: front-most first.
static bool PickTile(App& a, Vector2 w, int& ox, int& oy) {
    const Map& m = a.map;
    if (a.order.size() != (size_t)m.W * m.H || a.orderAngle != a.angle || a.orderW != m.W) RebuildOrder(a);
    PrepareHex();
    bool surface = a.mode == VIEW_SURFACE;
    for (int k = (int)a.order.size() - 1; k >= 0; k--) {
        int idx = a.order[k], x = idx % m.W, y = idx / m.W;
        int s = m.Top(x, y);
        Vector2 c = Proj(PlanX(x, y), PlanY(y), ElevPx(a, s));
        float dx = w.x - c.x, dy = w.y - c.y;
        if (std::fabs(dx) > R * 1.05f || dy < -R * ISO * 1.05f) continue;
        if (dy > R * ISO * 1.05f + (surface ? s * ESTEP : 0)) continue;
        // un-rotate into the hex's own frame
        float py = dy / ISO;
        float ux = dx * gV.c + py * gV.s, uy = -dx * gV.s + py * gV.c;
        float ax = std::fabs(ux), ay = std::fabs(uy);
        if (ax <= R * 0.8660254f && ay <= R - ax * 0.57735f) { ox = x; oy = y; return true; }
        if (surface && dy > 0) {  // on a wall below this top?
            float wall = 0;
            for (int i = 0; i < 6; i++) {
                if (!gWallVis[i]) continue;
                int nx, ny;
                int sn = EdgeNeighbour(m, x, y, i, nx, ny) ? m.Top(nx, ny) : 0;
                wall = std::max(wall, (s - sn) * ESTEP);
            }
            if (wall > 0 && std::fabs(dx) <= R * 0.85f && dy <= R * ISO * 0.6f + wall) { ox = x; oy = y; return true; }
        }
    }
    return false;
}

// ----------------------------------------------------- buildings and units
// Planar position of a unit (interpolated while moving)
static Vector2 UnitPlan(const App& a, const Unit& u, float* h) {
    float px = PlanX(u.x, u.y), py = PlanY(u.y), hh = TileH(a, u.x, u.y);
    if (u.Moving()) {
        int n = u.path[u.pathPos], nx = n % a.map.W, ny = n / a.map.W;
        float t = std::min(1.0f, u.stepT / a.game.StepTime(u));
        px += (PlanX(nx, ny) - px) * t;
        py += (PlanY(ny) - py) * t;
        hh += (TileH(a, nx, ny) - hh) * t;
    }
    if (h) *h = hh;
    return Vector2{px, py};
}
static Vector2 UnitPos(const App& a, const Unit& u) { float h; Vector2 p = UnitPlan(a, u, &h); return Proj(p.x, p.y, h); }

static void DrawFoundryTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    bool running = !b.queue.empty() && b.Total() + ORE_TO_MAT <= b.Cap();
    Color rust = Rgb(150, 84, 58), steel = Rgb(132, 140, 152), dark = Rgb(78, 82, 92);
    float t = (float)GetTime();
    if (i == 1 && j == 1) {  // furnace
        Cylinder(px, py, R * 0.72f, h, h + R * 1.1f, rust, Rgb(120, 66, 46));
        Cylinder(px, py, R * 0.55f, h + R * 1.1f, h + R * 1.5f, Shade(rust, 0.8f), running ? Rgb(255, 150 + (int)(40 * std::sin(t * 6)), 40) : Rgb(90, 60, 50));
        Vector2 mouth = Proj(px, py, h + R * 0.45f);
        if (running) DrawCircleV(mouth, R * 0.16f, Rgb(255, 190, 80));
        Portholes(px, py, R * 0.72f, h + R * 0.8f, 10, R * 0.045f, WindowCol(b.staffed), z);  // control windows
        Cylinder(px, py, R * 0.74f, h + R * 0.98f, h + R * 1.02f, Rgb(90, 70, 60), Rgb(90, 70, 60));      // catwalk
        if (b.staffed) { float wx, wy, vx, vy; NearSide(px, py, R * 0.8f, -R * 0.3f, wx, wy); NearSide(px, py, R * 0.8f, R * 0.3f, vx, vy); Worker(wx, wy, vx, vy, h, b.x * 0.7f, z); }
    } else if (j == 0 && i != 1) {  // chimneys with smoke
        Cylinder(px, py, R * 0.24f, h, h + R * 2.6f, Rgb(118, 112, 108), Rgb(60, 56, 54), 12);
        Cylinder(px, py, R * 0.26f, h + R * 2.0f, h + R * 2.2f, Rgb(200, 60, 50), Rgb(200, 60, 50), 12);
        HazardRing(px, py, R * 0.25f, h + R * 0.2f, h + R * 0.4f, 12);
        if (running)
            for (int k = 0; k < 3; k++) {
                float ph = std::fmod(t * 0.6f + k / 3.0f + i * 0.17f, 1.0f);
                Vector2 sp = Proj(px + ph * R * 0.6f, py - ph * R * 0.3f, h + R * (2.8f + ph * 1.6f));
                DrawCircleV(sp, R * (0.18f + ph * 0.3f), Rgb(190, 190, 195, (int)(150 * (1 - ph))));
            }
    } else if (j == 1) {  // tanks
        Cylinder(px, py, R * 0.5f, h, h + R * 0.9f, steel, Shade(steel, 1.2f));
        Dome(px, py, R * 0.5f, h + R * 0.9f, R * 0.25f, steel, Shade(steel, 0.8f), 0.6f / z);
    } else if (i == 1 && j == 2) {  // ore hopper: pile grows with the queue
        RoundBox(px, py, 0, R * 1.2f, R * 1.0f, R * 0.2f, h, h + R * 0.4f, dark, Shade(dark, 1.15f));
        BoxWindows(px, py, 0, R * 1.2f, R * 1.0f, h + R * 0.06f, R * 0.08f, R * 0.4f, HAZ_YELLOW, z);  // warning lamps
        float fill = (float)b.queue.size() / PROC_ORE_CAP;
        if (fill > 0) Heap(px, py, R * (0.2f + 0.3f * fill), h + R * 0.4f, R * 0.5f * fill, Rgb(170, 120, 80), Rgb(120, 85, 55), 0.5f / z);
    } else {  // sheds: workshops with windows, air units on the roof, supplies stacked outside
        RoundBox(px, py, 0.5f, R * 1.1f, R * 0.8f, R * 0.25f, h, h + R * 0.7f, Rgb(98, 104, 118), Rgb(150, 156, 168));
        BoxWindows(px, py, 0.5f, R * 1.1f, R * 0.8f, h + R * 0.38f, R * 0.14f, R * 0.24f, WindowCol(b.staffed), z);
        RoofUnit(px + R * 0.15f, py - R * 0.05f, 0.5f, h + R * 0.7f, z);
        if ((i + j) % 2 == 0) { float cx2, cy2; NearSide(px, py, R * 0.62f, R * 0.3f, cx2, cy2); Crates(cx2, cy2, 0.3f, h, i * 3 + j, z); }
    }
}

static void DrawWarehouseTile(const App& a, const Building& b, int bi, int i, int j, int x, int y, float px, float py, float h, float z) {
    const Map& m = a.map;
    Color panel = Rgb(222, 230, 238), tube = Rgb(170, 182, 196);
    // connecting tubes toward neighbours that are part of the same warehouse
    for (int e = 0; e < 6; e++) {
        int nx, ny;
        if (!EdgeNeighbour(m, x, y, e, nx, ny) || a.game.occ[(size_t)ny * m.W + nx] != bi) continue;
        float qx = (PlanX(nx, ny) + px) / 2, qy = (PlanY(ny) + py) / 2;
        float ang = std::atan2(qy - py, qx - px);
        RoundBox((px + qx) / 2, (py + qy) / 2, ang, COLW * 0.5f, R * 0.4f, R * 0.18f, h, h + R * 0.38f, tube, Shade(tube, 1.15f));
        TubeSeals(px, py, qx, qy, R * 0.4f, h, h + R * 0.38f);
    }
    bool big = (j == 1 && (i == 1 || i == 3));
    float r = big ? R * 0.88f : R * 0.62f;
    Cylinder(px, py, r, h, h + R * 0.12f, Rgb(96, 102, 114), Rgb(96, 102, 114), 14);  // sealed footing ring
    Dome(px, py, r, h + R * 0.12f, big ? R * 1.0f : R * 0.65f, panel, Rgb(120, 170, 200), 0.7f / z);
    Portholes(px, py, r * 0.98f, h + R * 0.28f, big ? 12 : 8, R * 0.04f, WindowCol(b.staffed), z);
    if (i == 0 && j == 0) LightMast(px + R * 0.6f, py + R * 0.3f, h, R * 1.5f, z);
    if (big && i == 3) Dish(px, py, h + R * 1.1f, R * 0.2f, 0.8f, z);
    if (j == 2 && i % 2 == 0) { float cx2, cy2; NearSide(px, py, R * 0.75f, 0, cx2, cy2); Crates(cx2, cy2, 0.4f, h, i + 5, z); }
}

static void DrawHarvesterSimple(const App& a, const Unit& u, float px, float py, float h, float ang, float z, bool sel) {
    float c = std::cos(ang), s = std::sin(ang);
    auto at = [&](float fwd, float side, float& ox, float& oy) { ox = px + fwd * c - side * s; oy = py + fwd * s + side * c; };
    float sx, sy;
    if (sel) {
        Vector2 sp = Proj(px, py, h);
        DrawEllipseLines((int)sp.x, (int)sp.y, R * 0.9f, R * 0.9f * ISO, UI_ACCENT);
    }
    Color yellow = Rgb(242, 180, 40), track = Rgb(44, 44, 50);
    // tracks (far one first)
    float d1 = DepthOf(px - s * R * 0.32f, py + c * R * 0.32f), d2 = DepthOf(px + s * R * 0.32f, py - c * R * 0.32f);
    float sides[2] = {0.32f, -0.32f};
    if (d1 > d2) std::swap(sides[0], sides[1]);
    int keep = gSurf;
    if (gSurf >= 0) gSurf = TX_TREAD;
    for (float sd : sides) { at(0, sd * R, sx, sy); RoundBox(sx, sy, ang, R * 1.05f, R * 0.26f, R * 0.12f, h, h + R * 0.26f, track, Rgb(70, 70, 78)); }
    gSurf = keep;
    // arm: boom + stick + bucket, animated while digging
    float swing = u.state == S_DIGGING ? std::sin((float)GetTime() * 4) * 0.35f : 0;
    float bx0, by0, bx1, by1, bx2, by2;
    at(R * 0.25f, 0, bx0, by0);
    at(R * 0.85f, 0, bx1, by1);
    at(R * (1.25f + swing * 0.2f), 0, bx2, by2);
    float hb0 = h + R * 0.7f, hb1 = h + R * (1.25f + swing * 0.3f), hb2 = h + R * (0.3f + swing * 0.5f);
    bool armFront = DepthOf(bx1, by1) > DepthOf(px, py);
    auto arm = [&]() {
        Line3(bx0, by0, hb0, bx1, by1, hb1, std::max(1.2f / z, R * 0.16f), Shade(yellow, 0.85f));
        Line3(bx1, by1, hb1, bx2, by2, hb2, std::max(1.0f / z, R * 0.12f), Shade(yellow, 0.75f));
        Vector2 b0 = Proj(bx2, by2, hb2), b1 = Proj(bx2, by2, hb2 - R * 0.25f);
        float bxx, byy; at(R * 1.45f, 0, bxx, byy);
        Vector2 b2 = Proj(bxx, byy, hb2 - R * 0.2f);
        Vector2 tri[3] = {b0, b1, b2};
        Poly(tri, 3, Rgb(90, 90, 96));
    };
    if (!armFront) arm();
    RoundBox(px, py, ang, R * 0.85f, R * 0.66f, R * 0.22f, h + R * 0.26f, h + R * 0.62f, yellow, Shade(yellow, 1.12f));
    at(-R * 0.12f, -R * 0.12f, sx, sy);
    RoundBox(sx, sy, ang, R * 0.42f, R * 0.38f, R * 0.12f, h + R * 0.62f, h + R * 1.0f, Rgb(70, 160, 200), Rgb(225, 225, 225));
    if (armFront) arm();
    // ore carried: small dots on the back
    for (int k = 0; k < (int)u.ore.size(); k++) {
        at(-R * 0.35f, (k - 2) * R * 0.13f, sx, sy);
        DrawCircleV(Proj(sx, sy, h + R * 0.66f), std::max(1.0f / z, R * 0.07f), Rgb(200, 140, 80));
    }
}

static void DrawGraderSimple(const App& a, const Unit& u, float px, float py, float h, float ang, float z, bool sel) {
    float c = std::cos(ang), s = std::sin(ang);
    auto at = [&](float fwd, float side, float& ox, float& oy) { ox = px + fwd * c - side * s; oy = py + fwd * s + side * c; };
    if (sel) {
        Vector2 sp = Proj(px, py, h);
        DrawEllipseLines((int)sp.x, (int)sp.y, R * 1.0f, R * 1.0f * ISO, UI_ACCENT);
    }
    Color orange = Rgb(236, 120, 36), track = Rgb(44, 44, 50);
    float sx, sy;
    float d1 = DepthOf(px - s * R * 0.34f, py + c * R * 0.34f), d2 = DepthOf(px + s * R * 0.34f, py - c * R * 0.34f);
    float sides[2] = {0.34f, -0.34f};
    if (d1 > d2) std::swap(sides[0], sides[1]);
    int keep = gSurf;
    if (gSurf >= 0) gSurf = TX_TREAD;
    for (float sd : sides) { at(0, sd * R, sx, sy); RoundBox(sx, sy, ang, R * 1.0f, R * 0.26f, R * 0.12f, h, h + R * 0.26f, track, Rgb(70, 70, 78)); }
    gSurf = keep;
    // blade in front, bobbing while grading
    float bob = u.state == S_GRADING ? std::fabs(std::sin((float)GetTime() * 3)) * R * 0.1f : 0;
    float bx, by;
    at(R * 0.68f, 0, bx, by);
    auto blade = [&]() {
        RoundBox(bx, by, ang, R * 0.14f, R * 1.0f, R * 0.04f, h + bob, h + bob + R * 0.34f, Rgb(150, 150, 156), Rgb(200, 200, 206));
    };
    bool bladeFront = DepthOf(bx, by) > DepthOf(px, py);
    if (!bladeFront) blade();
    RoundBox(px, py, ang, R * 0.8f, R * 0.62f, R * 0.2f, h + R * 0.26f, h + R * 0.58f, orange, Shade(orange, 1.12f));
    at(-R * 0.15f, 0, sx, sy);
    RoundBox(sx, sy, ang, R * 0.4f, R * 0.4f, R * 0.1f, h + R * 0.58f, h + R * 0.98f, Rgb(70, 160, 200), Rgb(225, 225, 225));
    if (bladeFront) blade();
    // fill carried: small heap on the back
    if (u.fill > 0) {
        at(-R * 0.45f, 0, sx, sy);
        float f = (float)u.fill / u.FillCap();
        Heap(sx, sy, R * (0.12f + 0.16f * f), h + R * 0.58f, R * 0.25f * f + R * 0.05f, Rgb(170, 120, 80), Rgb(120, 85, 55), 0.5f / z);
    }
}

static void DrawTruckSimple(const App& a, const Unit& u, float px, float py, float h, float ang, float z, bool sel) {
    float c = std::cos(ang), s = std::sin(ang);
    auto at = [&](float fwd, float side, float& ox, float& oy) { ox = px + fwd * c - side * s; oy = py + fwd * s + side * c; };
    if (sel) {
        Vector2 sp = Proj(px, py, h);
        DrawEllipseLines((int)sp.x, (int)sp.y, R * 1.3f, R * 1.3f * ISO, UI_ACCENT);
    }
    float sx, sy;
    // wheels: far side first, then body, then near side
    float farSide = DepthOf(px - s, py + c) < DepthOf(px + s, py - c) ? 1.0f : -1.0f;
    auto wheels = [&](float side) {
        for (float f : {-0.85f, -0.6f, -0.1f, 0.35f, 0.75f}) {
            at(R * f, side * R * 0.28f, sx, sy);
            Vector2 p = Proj(sx, sy, h + R * 0.12f);
            DrawCircleV(p, std::max(1.2f / z, R * 0.13f), Rgb(25, 25, 28));
        }
    };
    wheels(farSide);
    float tx, ty, kx, ky;
    at(-R * 0.25f, 0, tx, ty);
    at(R * 0.72f, 0, kx, ky);
    bool cabFront = DepthOf(kx, ky) > DepthOf(tx, ty);
    auto trailer = [&]() {
        RoundBox(tx, ty, ang, R * 1.35f, R * 0.5f, R * 0.1f, h + R * 0.18f, h + R * 0.72f, Rgb(196, 200, 210), Rgb(230, 232, 238));
        float fill = (float)u.Cargo() / u.CargoCap();
        if (fill > 0) {
            float fx, fy; at(-R * 0.25f - R * 0.6f * (1 - fill), 0, fx, fy);
            Color cc = u.food > 0 ? Rgb(120, 220, 90) : u.job == JOB_ORGANICS ? Rgb(170, 200, 90) : Rgb(240, 200, 90);
            RoundBox(fx, fy, ang, R * 1.2f * fill, R * 0.3f, R * 0.05f, h + R * 0.72f, h + R * 0.76f, cc, cc);
        }
    };
    auto cab = [&]() {
        RoundBox(kx, ky, ang, R * 0.45f, R * 0.5f, R * 0.14f, h + R * 0.18f, h + R * 0.78f, Rgb(205, 52, 44), Rgb(225, 80, 70));
        float wx, wy; at(R * 0.93f, 0, wx, wy);
        Vector2 w0 = Proj(wx - s * R * 0.2f, wy + c * R * 0.2f, h + R * 0.62f), w1 = Proj(wx + s * R * 0.2f, wy - c * R * 0.2f, h + R * 0.62f);
        DrawLineEx(w0, w1, std::max(1.0f / z, R * 0.12f), Rgb(120, 190, 230));
    };
    if (cabFront) { trailer(); cab(); } else { cab(); trailer(); }
    wheels(-farSide);
}

// ------------------------------------------------------------------ rovers
// Every vehicle is a sealed rover: big wheels on a dark chassis and a white
// pressurised cabin (airlock door, ladder, dark windows, a stripe in the
// vehicle's colour, beacon, headlights). What each one carries differs: the
// transport has a cargo deck and a crane, the harvester a digging arm and an ore
// hopper, the grader a blade and a fill bin. Far out, the simple versions are drawn.
struct Rover {
    float px, py, h, c, s, z;
    void At(float f, float sd, float& ox, float& oy) const { ox = px + f * c - sd * s; oy = py + f * s + sd * c; }
    Vector2 P(float f, float sd, float hh) const { float x, y; At(f, sd, x, y); return Proj(x, y, hh); }
    float Depth(float f, float sd) const { float x, y; At(f, sd, x, y); return DepthOf(x, y); }
    float FarSide() const { return DepthOf(px - s, py + c) < DepthOf(px + s, py - c) ? 1.0f : -1.0f; }
    float Lw() const { return std::max(0.6f / z, R * 0.02f); }
};
static const float ROVER_LOD = 9;  // below this many pixels per tile radius, draw the simple vehicle

// One wheel: tyre outline around both side faces, tread grooves, then rim, hub and turning spokes
static void RoverWheel(const Rover& v, float f, float sd, float RW, float WT, float SIDE, float spin) {
    float z = v.z, h = v.h;
    float inner = sd * (SIDE - WT * 0.5f), outer = sd * (SIDE + WT * 0.5f);
    bool outerNear = v.Depth(f, outer) > v.Depth(f, inner);
    float faceFar = outerNear ? inner : outer, faceNear = outerNear ? outer : inner;
    static constexpr int N = 14;  // static: MSVC cannot use a captured local as an array size in a lambda
    auto disc = [&](float side, float rad, Color col) {
        Vector2 q[N];
        for (int k = 0; k < N; k++) { float an = k * 2 * PI / N; q[k] = v.P(f + std::cos(an) * rad, side, h + RW + std::sin(an) * rad); }
        Poly(q, N, col);
    };
    {
        Vector2 pts[2 * N], hull[2 * N + 2];
        for (int k = 0; k < N; k++) {
            float an = k * 2 * PI / N;
            pts[k] = v.P(f + std::cos(an) * RW, faceFar, h + RW + std::sin(an) * RW);
            pts[N + k] = v.P(f + std::cos(an) * RW, faceNear, h + RW + std::sin(an) * RW);
        }
        std::sort(pts, pts + 2 * N, [](Vector2 l, Vector2 r2) { return l.x < r2.x || (l.x == r2.x && l.y < r2.y); });
        auto cross = [](Vector2 o, Vector2 p1, Vector2 p2) { return (p1.x - o.x) * (p2.y - o.y) - (p1.y - o.y) * (p2.x - o.x); };
        int m = 0;
        for (int k = 0; k < 2 * N; k++) { while (m >= 2 && cross(hull[m - 2], hull[m - 1], pts[k]) <= 0) m--; hull[m++] = pts[k]; }
        for (int k = 2 * N - 2, lo = m + 1; k >= 0; k--) { while (m >= lo && cross(hull[m - 2], hull[m - 1], pts[k]) <= 0) m--; hull[m++] = pts[k]; }
        Poly(hull, m - 1, Rgb(26, 26, 30));
    }
    float fd = v.c * gV.s + v.s * gV.c;  // how much the forward direction points at the viewer
    for (int k = 0; k < 16; k++) {
        float an = spin + k * 2 * PI / 16;
        if (std::cos(an) * fd + std::sin(an) * 0.7f < 0.15f) continue;
        DrawLineEx(v.P(f + std::cos(an) * RW, faceFar, h + RW + std::sin(an) * RW), v.P(f + std::cos(an) * RW, faceNear, h + RW + std::sin(an) * RW),
                   std::max(0.6f / z, R * 0.022f), Rgb(52, 52, 58));
    }
    float face = std::fabs(-v.s * gV.s + v.c * gV.c);  // 1 = side seen straight on, 0 = edge-on
    if (face < 0.2f) return;
    disc(faceNear, RW, Rgb(36, 36, 42));
    for (int k = 0; k < 12; k++) {
        float an = spin + k * 2 * PI / 12;
        DrawLineEx(v.P(f + std::cos(an) * RW * 0.82f, faceNear, h + RW + std::sin(an) * RW * 0.82f),
                   v.P(f + std::cos(an) * RW, faceNear, h + RW + std::sin(an) * RW), std::max(0.6f / z, R * 0.025f), Rgb(18, 18, 22));
    }
    float rimSide = faceNear + (outerNear ? 0.002f : -0.002f) * R;
    disc(rimSide, RW * 0.6f, Rgb(176, 180, 188));
    disc(rimSide, RW * 0.46f, Rgb(140, 144, 152));
    for (int k = 0; k < 3; k++) {
        float an = spin + k * 2 * PI / 3;
        DrawLineEx(v.P(f, rimSide, h + RW), v.P(f + std::cos(an) * RW * 0.56f, rimSide, h + RW + std::sin(an) * RW * 0.56f), std::max(0.8f / z, R * 0.05f), Rgb(196, 200, 208));
    }
    disc(rimSide, RW * 0.16f, Rgb(60, 62, 70));
    if (outerNear) DrawCircleV(v.P(f + RW * 0.3f, rimSide, h + RW * 1.35f), std::max(0.5f / z, R * 0.015f), Rgb(200, 50, 44));
}
// A row of wheels on one side, far ones first
static void RoverWheelRow(const Rover& v, const float* WF, int n, float sd, float RW, float WT, float SIDE, float spin) {
    int order[8];
    for (int k = 0; k < n; k++) order[k] = k;
    std::sort(order, order + n, [&](int l, int r2) { return v.Depth(WF[l], 0) < v.Depth(WF[r2], 0); });
    for (int k = 0; k < n; k++) RoverWheel(v, WF[order[k]], sd, RW, WT, SIDE, spin);
}

// The sealed crew cabin. cabF: its middle along the vehicle; hl, hw: half length and
// width; cb0: floor height; hs: height scale; roof: 0 solar panels, 1 light bar, 2 antenna only.
static void RoverCabin(const Rover& v, float cabF, float hl, float hw, float cb0, float hs, Color accent, int roof, int id, bool night) {
    float z = v.z, lw = v.Lw(), t = (float)GetTime();
    Color white = Rgb(228, 230, 234), glass = Rgb(36, 50, 70);
    float farSide = v.FarSide();
    auto poly = [&](float shrink, float chamf, Vector2* out) {
        const float L[6][2] = {{-1, -1}, {1 - chamf, -1}, {1.05f, -1 + chamf}, {1.05f, 1 - chamf}, {1 - chamf, 1}, {-1, 1}};
        for (int k = 0; k < 6; k++) {
            float lf = L[k][0] * hl * (k == 0 || k == 5 ? 1.0f : 1.0f - shrink * 0.4f), ls = L[k][1] * hw * (1.0f - shrink);
            float x, y; v.At(cabF + lf, ls, x, y);
            out[k] = Vector2{x, y};
        }
    };
    auto H = [&](float k) { return cb0 + R * k * hs; };
    Vector2 p[6];
    poly(0, 0.35f, p);
    Prism(p, 6, H(0), H(0.2f), white, white);
    { int keep = gSurf; gSurf = -1; Prism(p, 6, H(0.2f), H(0.25f), accent, accent); gSurf = keep; }
    Prism(p, 6, H(0.25f), H(0.34f), white, white);
    { int keep = gSurf; gSurf = -1; Prism(p, 6, H(0.34f), H(0.5f), glass, glass); gSurf = keep; }
    Vector2 q[6];
    poly(0.14f, 0.55f, q);
    Prism(q, 6, H(0.5f), H(0.66f), white, Shade(white, 1.04f));
    for (float f : {-0.05f * hl, 0.6f * hl}) for (float sd : {-1.01f * hw, 1.01f * hw})
        DrawLineEx(v.P(cabF + f, sd, H(0.34f)), v.P(cabF + f, sd, H(0.5f)), lw, Rgb(200, 204, 210));
    // airlock door on the side turned to the viewer, with a ladder down to the ground
    float sd = -farSide, df = cabF - hl * 0.35f;
    float dx, dy; v.At(df, sd * hw, dx, dy);
    SealedDoor(dx, dy, -v.s * sd, v.c * sd, R * 0.2f, R * 0.4f * hs, H(0.02f), z);
    if ((-v.s * sd) * gV.s + (v.c * sd) * gV.c > 0.05f && cb0 > v.h + R * 0.08f) {
        for (float o : {-0.07f, 0.07f}) DrawLineEx(v.P(df + R * o, sd * (hw + R * 0.05f), H(0.02f)), v.P(df + R * o, sd * (hw + R * 0.09f), v.h + R * 0.04f), lw, Rgb(180, 60, 50));
        for (int k = 1; k <= 3; k++) {
            float tt = k / 4.0f, side = sd * (hw + R * (0.05f + 0.04f * tt)), hh = H(0.02f) + (v.h + R * 0.04f - H(0.02f)) * tt;
            DrawLineEx(v.P(df - R * 0.07f, side, hh), v.P(df + R * 0.07f, side, hh), lw, Rgb(180, 60, 50));
        }
    }
    float top = H(0.66f);
    if (roof == 0) {  // solar panels
        for (float f : {-0.33f * hl, 0.28f * hl}) {
            Vector2 sp[4] = {v.P(cabF + f - hl * 0.25f, -hw * 0.52f, top + R * 0.02f), v.P(cabF + f + hl * 0.25f, -hw * 0.52f, top + R * 0.02f),
                             v.P(cabF + f + hl * 0.25f, hw * 0.52f, top + R * 0.02f), v.P(cabF + f - hl * 0.25f, hw * 0.52f, top + R * 0.02f)};
            Poly(sp, 4, Rgb(40, 60, 120));
            for (int k = 0; k < 4; k++) DrawLineEx(sp[k], sp[(k + 1) % 4], lw, Rgb(150, 160, 190));
        }
    } else if (roof == 1) {  // work light bar across the front of the roof
        Vector2 b0 = v.P(cabF + hl * 0.55f, -hw * 0.7f, top + R * 0.06f), b1 = v.P(cabF + hl * 0.55f, hw * 0.7f, top + R * 0.06f);
        DrawLineEx(b0, b1, std::max(1.0f / z, R * 0.05f), Rgb(60, 62, 70));
        for (int k = -1; k <= 1; k++) DrawCircleV(v.P(cabF + hl * 0.58f, hw * 0.5f * k, top + R * 0.06f), std::max(0.7f / z, R * 0.03f), night ? Rgb(255, 250, 220) : Rgb(220, 224, 230));
    }
    DrawLineEx(v.P(cabF - hl * 0.6f, hw * 0.55f, top), v.P(cabF - hl * 0.6f, hw * 0.55f, top + R * 0.35f), lw, Rgb(170, 174, 182));  // antenna
    bool on = std::fmod(t + id * 0.37f, 1.0f) < 0.3f;
    Vector2 bc = v.P(cabF - hl * 0.65f, -hw * 0.55f, top + R * 0.05f);
    DrawCircleV(bc, std::max(0.8f / z, R * 0.045f), on ? Rgb(255, 170, 40) : Rgb(130, 90, 30));
    if (on) DrawCircleV(bc, R * 0.14f, Rgb(255, 170, 40, 50));
    if (v.c * gV.s + v.s * gV.c > 0)  // headlights on the nose
        for (float sdd : {-0.58f, 0.58f}) DrawCircleV(v.P(cabF + hl * 1.08f, hw * sdd, H(0.12f)), std::max(0.8f / z, R * 0.04f), night ? Rgb(255, 250, 220) : Rgb(220, 224, 230));
}
// Headlight beams on the ground ahead (night only), drawn before the vehicle
static void RoverBeams(const Rover& v, float nose) {
    for (float sd : {-0.2f, 0.2f}) {
        Vector2 q[4] = {v.P(nose, R * sd, v.h), v.P(nose, R * (sd + 0.05f), v.h), v.P(nose + R * 1.35f, R * (sd * 2.2f + 0.35f), v.h), v.P(nose + R * 1.35f, R * (sd * 2.2f - 0.35f), v.h)};
        Poly(q, 4, Rgb(255, 236, 180, 34));
    }
}

// Transport: four wheels per side, cabin in front, cargo deck with crates and a crane
static void DrawTruck(const App& a, const Unit& u, float px, float py, float h, float ang, float z, bool sel) {
    if (R * z < ROVER_LOD) { DrawTruckSimple(a, u, px, py, h, ang, z, sel); return; }
    Rover v{px, py, h, std::cos(ang), std::sin(ang), z};
    if (sel) { Vector2 sp = Proj(px, py, h); DrawEllipseLines((int)sp.x, (int)sp.y, R * 1.3f, R * 1.3f * ISO, UI_ACCENT); }
    float t = (float)GetTime();
    bool moving = u.Moving(), night = a.game.Sun() < 0.25f;
    float spin = moving ? t * 7.0f + u.id : u.id * 0.7f;
    float hb = h + (moving ? std::sin(t * 11 + u.id * 1.7f) * R * 0.012f : 0);
    Color frame = Rgb(46, 48, 56);
    if (night) RoverBeams(v, R * 0.85f);
    const float RW = R * 0.21f, WT = R * 0.14f, SIDE = R * 0.37f;
    const float WF[4] = {-0.78f * R, -0.46f * R, 0.18f * R, 0.6f * R};
    float farSide = v.FarSide();
    RoverWheelRow(v, WF, 4, farSide, RW, WT, SIDE, spin);
    float fx, fy;
    v.At(-R * 0.05f, 0, fx, fy);
    RoundBox(fx, fy, ang, R * 1.78f, R * 0.5f, R * 0.06f, hb + RW * 0.7f, hb + RW * 1.45f, frame, Shade(frame, 1.2f));
    float deckF = -R * 0.47f, deckTop = hb + RW * 1.45f + R * 0.06f;
    v.At(deckF, 0, fx, fy);
    RoundBox(fx, fy, ang, R * 0.98f, R * 0.68f, R * 0.04f, hb + RW * 1.45f, deckTop, Rgb(84, 88, 98), Rgb(110, 114, 124));
    auto deckLoad = [&]() {
        float fill = u.CargoCap() > 0 ? std::min(1.0f, (float)u.Cargo() / u.CargoCap()) : 0;
        int n = fill > 0 ? std::max(1, (int)std::ceil(fill * 6 - 0.01f)) : 0;
        Color cc;
        if (u.food > 0) cc = Rgb(110, 200, 90);
        else {
            int best = u.elem;
            if (best < 0) { int64_t bv = 0; for (int e = 0; e < E_COUNT; e++) if (u.mat[e] > bv) { bv = u.mat[e]; best = e; } }
            cc = best >= 0 ? Mix(COMP_COL[best], Rgb(150, 140, 120), 0.25f) : Rgb(200, 170, 90);
        }
        struct Crate { float f, sd, d; };
        Crate cr[6];
        for (int k = 0; k < n; k++) {
            float f = deckF + R * (0.3f - 0.3f * (k / 2)), sd = (k % 2 ? 0.16f : -0.16f) * R;
            cr[k] = {f, sd, v.Depth(f, sd)};
        }
        std::sort(cr, cr + n, [](const Crate& l, const Crate& r2) { return l.d < r2.d; });
        int keep = gSurf; gSurf = -1;
        for (int k = 0; k < n; k++) {
            float x, y; v.At(cr[k].f, cr[k].sd, x, y);
            RoundBox(x, y, ang, R * 0.22f, R * 0.22f, R * 0.02f, deckTop, deckTop + R * 0.1f, cc, cc);
            RoundBox(x, y, ang, R * 0.225f, R * 0.225f, R * 0.02f, deckTop + R * 0.1f, deckTop + R * 0.13f, Shade(cc, 0.55f), Shade(cc, 0.55f));
            RoundBox(x, y, ang, R * 0.22f, R * 0.22f, R * 0.02f, deckTop + R * 0.13f, deckTop + R * 0.22f, cc, Shade(cc, 1.25f));
            DrawCircleV(Proj(x, y, deckTop + R * 0.22f), std::max(0.5f / z, R * 0.025f), Shade(cc, 0.6f));
        }
        gSurf = keep;
        float w = std::max(0.8f / z, R * 0.035f);
        for (float sd : {-0.31f, 0.31f}) { float rx, ry; v.At(deckF - R * 0.46f, sd * R, rx, ry); Line3(rx, ry, deckTop, rx, ry, deckTop + R * 0.2f, w, HAZ_YELLOW); }
        float r0x, r0y, r1x, r1y;
        v.At(deckF - R * 0.46f, -0.31f * R, r0x, r0y); v.At(deckF - R * 0.46f, 0.31f * R, r1x, r1y);
        Line3(r0x, r0y, deckTop + R * 0.2f, r1x, r1y, deckTop + R * 0.2f, w, HAZ_YELLOW);
    };
    float cabF = R * 0.4f, cb0 = deckTop - R * 0.06f;
    auto cabin = [&]() { RoverCabin(v, cabF, R * 0.36f, R * 0.31f, cb0, 1.0f, Rgb(200, 50, 44), 0, u.id, night); };
    auto crane = [&]() {
        bool working = u.state == S_LOADING || u.state == S_DROPPING;
        float sw = working ? std::sin(t * 2.2f + u.id) * 0.5f : 0.25f;
        float baseF = cabF - R * 0.3f, baseS = R * 0.17f, top = cb0 + R * 0.66f;
        float bx, by; v.At(baseF, baseS, bx, by);
        Cylinder(bx, by, R * 0.06f, top, top + R * 0.12f, HAZ_YELLOW, Shade(HAZ_YELLOW, 1.1f), 8);
        float tx2, ty2; v.At(baseF - R * 0.55f * std::cos(sw), baseS - R * 0.55f * std::sin(sw), tx2, ty2);
        Line3(bx, by, top + R * 0.12f, tx2, ty2, top + R * 0.3f, std::max(1.0f / z, R * 0.05f), HAZ_YELLOW);
        float hookH = deckTop + R * (working ? 0.3f + 0.12f * std::sin(t * 3 + u.id) : 0.4f);
        DrawLineEx(Proj(tx2, ty2, top + R * 0.3f), Proj(tx2, ty2, hookH), std::max(0.5f / z, R * 0.012f), Rgb(40, 40, 44));
        DrawCircleV(Proj(tx2, ty2, hookH), std::max(0.6f / z, R * 0.025f), Rgb(60, 60, 66));
    };
    if (v.Depth(cabF, 0) > v.Depth(deckF, 0)) { deckLoad(); cabin(); crane(); }
    else { cabin(); crane(); deckLoad(); }
    RoverWheelRow(v, WF, 4, -farSide, RW, WT, SIDE, spin);
}

// Harvester: three wheels per side, a yellow digging arm in front, cabin in the
// middle and an open ore hopper at the back that fills with ore
static void DrawHarvester(const App& a, const Unit& u, float px, float py, float h, float ang, float z, bool sel) {
    if (R * z < ROVER_LOD) { DrawHarvesterSimple(a, u, px, py, h, ang, z, sel); return; }
    Rover v{px, py, h, std::cos(ang), std::sin(ang), z};
    if (sel) { Vector2 sp = Proj(px, py, h); DrawEllipseLines((int)sp.x, (int)sp.y, R * 1.1f, R * 1.1f * ISO, UI_ACCENT); }
    float t = (float)GetTime();
    bool moving = u.Moving(), night = a.game.Sun() < 0.25f, digging = u.state == S_DIGGING;
    float spin = moving ? t * 7.0f + u.id : u.id * 0.7f;
    float hb = h + (moving ? std::sin(t * 11 + u.id * 1.3f) * R * 0.012f : 0);
    Color yellow = Rgb(242, 180, 40), frame = Rgb(46, 48, 56);
    if (night) RoverBeams(v, R * 0.5f);
    const float RW = R * 0.22f, WT = R * 0.15f, SIDE = R * 0.36f;
    const float WF[3] = {-0.6f * R, -0.1f * R, 0.4f * R};
    float farSide = v.FarSide();
    RoverWheelRow(v, WF, 3, farSide, RW, WT, SIDE, spin);
    float fx, fy;
    v.At(-R * 0.05f, 0, fx, fy);
    float deckTop = hb + RW * 1.5f;
    RoundBox(fx, fy, ang, R * 1.5f, R * 0.5f, R * 0.06f, hb + RW * 0.7f, deckTop, frame, Shade(frame, 1.2f));
    // ore hopper: an open bin with yellow sides, ore heaped inside
    auto hopper = [&]() {
        float hf = -R * 0.55f, hx, hy; v.At(hf, 0, hx, hy);
        RoundBox(hx, hy, ang, R * 0.55f, R * 0.62f, R * 0.04f, deckTop, deckTop + R * 0.26f, yellow, Shade(frame, 0.9f));
        int n = (int)u.ore.size();
        if (n > 0) {
            float f = std::min(1.0f, n / 5.0f);
            Heap(hx, hy, R * (0.14f + 0.12f * f), deckTop + R * 0.2f, R * 0.08f + R * 0.16f * f, Rgb(176, 124, 82), Rgb(120, 85, 55), 0.5f / z);
        }
    };
    // digging arm: boom, stick and bucket, animated while digging
    auto arm = [&]() {
        float swing = digging ? std::sin(t * 4) * 0.35f : 0;
        float bx0, by0, bx1, by1, bx2, by2, bxx, byy;
        v.At(R * 0.3f, 0, bx0, by0);
        v.At(R * 0.85f, 0, bx1, by1);
        v.At(R * (1.2f + swing * 0.2f), 0, bx2, by2);
        v.At(R * (1.4f + swing * 0.2f), 0, bxx, byy);
        float hb0 = deckTop + R * 0.12f, hb1 = deckTop + R * (0.7f + swing * 0.3f), hb2 = hb + R * (0.25f + swing * 0.5f);
        Cylinder(bx0, by0, R * 0.11f, deckTop, deckTop + R * 0.16f, Shade(yellow, 0.8f), yellow, 10);
        Line3(bx0, by0, hb0, bx1, by1, hb1, std::max(1.2f / z, R * 0.13f), Shade(yellow, 0.9f));
        Line3(bx0, by0, hb0 + R * 0.06f, bx1, by1, hb1 + R * 0.04f, std::max(0.6f / z, R * 0.03f), HAZ_BLACK);  // hydraulic ram
        Line3(bx1, by1, hb1, bx2, by2, hb2, std::max(1.0f / z, R * 0.1f), Shade(yellow, 0.78f));
        Vector2 tri[3] = {Proj(bx2, by2, hb2), Proj(bx2, by2, hb2 - R * 0.25f), Proj(bxx, byy, hb2 - R * 0.2f)};
        Poly(tri, 3, Rgb(90, 90, 96));
        for (int k = 0; k < 3; k++) {  // bucket teeth
            float tx, ty; v.At(R * (1.4f + swing * 0.2f), (k - 1) * R * 0.06f, tx, ty);
            DrawCircleV(Proj(tx, ty, hb2 - R * 0.2f), std::max(0.5f / z, R * 0.02f), Rgb(200, 200, 206));
        }
        if (digging) for (int k = 0; k < 3; k++) {  // dust
            float ph = std::fmod(t * 0.9f + k / 3.0f, 1.0f);
            DrawCircleV(Proj(bxx, byy, hb + R * ph * 0.5f), R * (0.08f + ph * 0.18f), Rgb(170, 140, 100, (int)(120 * (1 - ph))));
        }
    };
    float cabF = -R * 0.02f;
    auto cabin = [&]() { RoverCabin(v, cabF, R * 0.27f, R * 0.29f, deckTop, 0.95f, yellow, 1, u.id, night); };
    // back to front along the vehicle: hopper, cabin, arm (or reversed when it faces away)
    if (v.Depth(R, 0) > v.Depth(-R, 0)) { hopper(); cabin(); arm(); }
    else { arm(); cabin(); hopper(); }
    RoverWheelRow(v, WF, 3, -farSide, RW, WT, SIDE, spin);
}

// Grader: two huge wheels per side, a wide blade in front, a tall narrow cabin and
// a fill bin at the back that heaps up with the ground it carries
static void DrawGrader(const App& a, const Unit& u, float px, float py, float h, float ang, float z, bool sel) {
    if (R * z < ROVER_LOD) { DrawGraderSimple(a, u, px, py, h, ang, z, sel); return; }
    Rover v{px, py, h, std::cos(ang), std::sin(ang), z};
    if (sel) { Vector2 sp = Proj(px, py, h); DrawEllipseLines((int)sp.x, (int)sp.y, R * 1.1f, R * 1.1f * ISO, UI_ACCENT); }
    float t = (float)GetTime();
    bool moving = u.Moving(), night = a.game.Sun() < 0.25f, grading = u.state == S_GRADING;
    float spin = moving ? t * 5.0f + u.id : u.id * 0.7f;
    float hb = h + (moving || grading ? std::sin(t * 9 + u.id * 1.1f) * R * 0.012f : 0);
    Color orange = Rgb(236, 120, 36), frame = Rgb(46, 48, 56);
    if (night) RoverBeams(v, R * 0.95f);
    const float RW = R * 0.28f, WT = R * 0.18f, SIDE = R * 0.38f;
    const float WF[2] = {-0.45f * R, 0.32f * R};
    float farSide = v.FarSide();
    RoverWheelRow(v, WF, 2, farSide, RW, WT, SIDE, spin);
    float fx, fy;
    v.At(-R * 0.05f, 0, fx, fy);
    float deckTop = hb + RW * 1.3f;
    RoundBox(fx, fy, ang, R * 1.3f, R * 0.46f, R * 0.06f, hb + RW * 0.6f, deckTop, frame, Shade(frame, 1.2f));
    auto blade = [&]() {
        float bob = grading ? std::fabs(std::sin(t * 3)) * R * 0.1f : R * 0.04f;
        float bx, by; v.At(R * 0.78f, 0, bx, by);
        for (float sd : {-0.2f, 0.2f}) {  // push arms
            float ax, ay, cx2, cy2; v.At(R * 0.2f, sd * R, ax, ay); v.At(R * 0.74f, sd * R, cx2, cy2);
            Line3(ax, ay, deckTop - R * 0.05f, cx2, cy2, hb + bob + R * 0.2f, std::max(0.8f / z, R * 0.06f), Shade(orange, 0.8f));
        }
        RoundBox(bx, by, ang, R * 0.12f, R * 1.05f, R * 0.04f, hb + bob, hb + bob + R * 0.32f, Rgb(150, 150, 156), Rgb(200, 200, 206));
        // warning stripes along the top edge of the blade
        for (int k = 0; k < 7; k++) {
            float s0 = -0.52f + k * 0.15f, s1 = s0 + 0.15f;
            Vector2 q[4] = {v.P(R * 0.84f, R * s0, hb + bob + R * 0.24f), v.P(R * 0.84f, R * s1, hb + bob + R * 0.24f), v.P(R * 0.84f, R * s1, hb + bob + R * 0.32f), v.P(R * 0.84f, R * s0, hb + bob + R * 0.32f)};
            if (v.c * gV.s + v.s * gV.c > 0) Poly(q, 4, k % 2 ? HAZ_BLACK : HAZ_YELLOW);
        }
        if (grading) for (int k = 0; k < 3; k++) {
            float ph = std::fmod(t * 0.8f + k / 3.0f, 1.0f), dx, dy; v.At(R * (0.95f + ph * 0.2f), (k - 1) * R * 0.3f, dx, dy);
            DrawCircleV(Proj(dx, dy, hb + R * ph * 0.4f), R * (0.08f + ph * 0.16f), Rgb(170, 140, 100, (int)(110 * (1 - ph))));
        }
    };
    auto bin = [&]() {
        float hf = -R * 0.5f, hx, hy; v.At(hf, 0, hx, hy);
        RoundBox(hx, hy, ang, R * 0.46f, R * 0.56f, R * 0.04f, deckTop, deckTop + R * 0.22f, orange, Shade(frame, 0.9f));
        if (u.fill > 0) {
            float f = (float)u.fill / u.FillCap();
            Heap(hx, hy, R * (0.1f + 0.12f * f), deckTop + R * 0.18f, R * 0.05f + R * 0.18f * f, Rgb(170, 120, 80), Rgb(120, 85, 55), 0.5f / z);
        }
    };
    float cabF = R * 0.02f;
    auto cabin = [&]() { RoverCabin(v, cabF, R * 0.22f, R * 0.24f, deckTop, 1.1f, orange, 2, u.id, night); };
    if (v.Depth(R, 0) > v.Depth(-R, 0)) { bin(); cabin(); blade(); }
    else { blade(); cabin(); bin(); }
    RoverWheelRow(v, WF, 2, -farSide, RW, WT, SIDE, spin);
}

// Which tile of a footprint this is (0 = anchor)
static int FootIndex(const Game& g, const Building& b, int tile) {
    std::vector<int> fp;
    g.Footprint(b.type, b.x, b.y, fp, b.rot);
    for (size_t k = 0; k < fp.size(); k++) if (fp[k] == tile) return (int)k;
    return 0;
}

static void DrawPumpTile(const App& a, const Building& b, int tile, float px, float py, float h, float z) {
    int k = FootIndex(a.game, b, tile);
    bool running = b.target >= 0 && !b.tankFull;
    Color steel = Rgb(120, 130, 146), yellow = Rgb(240, 190, 50);
    // floating platform on every tile
    Cylinder(px, py, R * 0.8f, h - R * 0.05f, h + R * 0.2f, Rgb(80, 86, 98), Rgb(110, 116, 128), 14);
    if (k == 0) {  // pump house
        RoundBox(px, py, 0.3f, R * 0.95f, R * 0.75f, R * 0.25f, h + R * 0.2f, h + R * 0.95f, steel, Shade(steel, 1.2f));
        BoxWindows(px, py, 0.3f, R * 0.95f, R * 0.75f, h + R * 0.55f, R * 0.13f, R * 0.25f, WindowCol(b.staffed), z);
        if (b.staffed) { float wx, wy, vx, vy; NearSide(px, py, R * 0.75f, -R * 0.25f, wx, wy); NearSide(px, py, R * 0.75f, R * 0.3f, vx, vy); Worker(wx, wy, vx, vy, h + R * 0.2f, tile * 0.3f, z); }
        Cylinder(px + R * 0.2f, py - R * 0.1f, R * 0.12f, h + R * 0.95f, h + R * 1.5f, Rgb(90, 90, 96), Rgb(60, 60, 66), 10);
    } else if (k == 1) {  // pump jack, rocking while it runs
        float rock = running ? std::sin((float)GetTime() * 2.5f) * 0.35f : 0;
        Cylinder(px, py, R * 0.18f, h + R * 0.2f, h + R * 1.1f, Shade(yellow, 0.8f), yellow, 10);
        float bx0 = px - R * 0.7f, bx1 = px + R * 0.7f;
        Line3(bx0, py, h + R * (1.1f + rock), bx1, py, h + R * (1.1f - rock), std::max(1.2f / z, R * 0.18f), yellow);
        Line3(bx1, py, h + R * (1.1f - rock), bx1, py, h + R * 0.2f, std::max(1.0f / z, R * 0.07f), Rgb(60, 60, 66));
    } else {  // intake tank, with seams and hatches
        Cylinder(px, py, R * 0.45f, h + R * 0.2f, h + R * 0.9f, Rgb(70, 140, 220), Rgb(120, 180, 240));
        Mullions(px, py, R * 0.45f, h + R * 0.2f, h + R * 0.9f, 6, z);
        Portholes(px, py, R * 0.45f, h + R * 0.6f, 4, R * 0.04f, Rgb(230, 230, 236), z);
    }
}

// Ice boiler: a heater house, a boiling drum with steam and a condenser, on the ice
static void DrawBoilerTile(const App& a, const Building& b, int tile, float px, float py, float h, float z) {
    int k = FootIndex(a.game, b, tile);
    bool running = b.staffed && b.target >= 0 && !b.tankFull;
    Color steel = Rgb(126, 136, 150), red = Rgb(200, 80, 60);
    Cylinder(px, py, R * 0.8f, h - R * 0.02f, h + R * 0.15f, Rgb(84, 90, 102), Rgb(112, 118, 130), 14);
    float t = (float)GetTime();
    if (k == 0) {  // heater house with a red-hot vent
        RoundBox(px, py, 0.3f, R * 0.95f, R * 0.75f, R * 0.25f, h + R * 0.15f, h + R * 0.9f, steel, Shade(steel, 1.2f));
        BoxWindows(px, py, 0.3f, R * 0.95f, R * 0.75f, h + R * 0.6f, R * 0.12f, R * 0.25f, WindowCol(b.staffed), z);
        RoofUnit(px - R * 0.1f, py, 0.3f, h + R * 0.9f, z);
        if (b.staffed) { float wx, wy, vx, vy; NearSide(px, py, R * 0.75f, -R * 0.3f, wx, wy); NearSide(px, py, R * 0.75f, R * 0.25f, vx, vy); Worker(wx, wy, vx, vy, h + R * 0.15f, tile * 0.4f, z); }
        Vector2 v = Proj(px, py + R * 0.3f, h + R * 0.45f);
        DrawCircleV(v, R * 0.14f, running ? Rgb(255, 140 + (int)(40 * std::sin(t * 5)), 50) : Rgb(90, 60, 50));
    } else if (k == 1) {  // boiling drum with steam
        Cylinder(px, py, R * 0.5f, h + R * 0.15f, h + R * 1.2f, red, Shade(red, 1.2f), 14);
        Dome(px, py, R * 0.5f, h + R * 1.2f, R * 0.2f, Shade(red, 0.9f), Shade(red, 0.7f), 0.6f / z);
        if (running)
            for (int s2 = 0; s2 < 3; s2++) {
                float ph = std::fmod(t * 0.7f + s2 / 3.0f, 1.0f);
                DrawCircleV(Proj(px - ph * R * 0.3f, py - ph * R * 0.2f, h + R * (1.5f + ph * 1.4f)), R * (0.16f + ph * 0.3f), Rgb(235, 240, 245, (int)(170 * (1 - ph))));
            }
    } else {  // condenser coil
        Cylinder(px, py, R * 0.4f, h + R * 0.15f, h + R * 0.8f, Rgb(70, 140, 220), Rgb(120, 180, 240), 14);
        for (int c = 0; c < 3; c++) Cylinder(px, py, R * 0.44f, h + R * (0.28f + c * 0.18f), h + R * (0.32f + c * 0.18f), steel, steel, 14);
    }
}

// Water intake: a float with a small blue pump drum, a rocking arm and a hose down into the water
static void DrawIntakeTile(const App& a, const Building& b, float px, float py, float h, float z) {
    (void)a;
    bool running = b.staffed && b.target >= 0 && !b.tankFull;
    Color yellow = Rgb(240, 190, 50), steel = Rgb(120, 130, 146);
    Cylinder(px, py, R * 0.78f, h - R * 0.05f, h + R * 0.16f, Rgb(80, 86, 98), Rgb(110, 116, 128), 14);   // float
    HazardRing(px, py, R * 0.79f, h + R * 0.06f, h + R * 0.16f, 14);
    Cylinder(px - R * 0.25f, py + R * 0.15f, R * 0.32f, h + R * 0.16f, h + R * 0.75f, Rgb(70, 140, 220), Rgb(120, 180, 240), 12);  // pump drum
    Mullions(px - R * 0.25f, py + R * 0.15f, R * 0.32f, h + R * 0.16f, h + R * 0.75f, 4, z);
    RoundBox(px + R * 0.3f, py - R * 0.2f, 0.3f, R * 0.45f, R * 0.4f, R * 0.12f, h + R * 0.16f, h + R * 0.55f, steel, Shade(steel, 1.2f));  // motor box
    float rock = running ? std::sin((float)GetTime() * 3.0f) * 0.25f : 0;  // rocking arm
    Cylinder(px + R * 0.3f, py - R * 0.2f, R * 0.07f, h + R * 0.55f, h + R * 0.9f, Shade(yellow, 0.8f), yellow, 8);
    Line3(px - R * 0.15f, py - R * 0.2f, h + R * (0.9f + rock), px + R * 0.7f, py - R * 0.2f, h + R * (0.9f - rock), std::max(1.0f / z, R * 0.1f), yellow);
    Line3(px + R * 0.7f, py - R * 0.2f, h + R * (0.9f - rock), px + R * 0.7f, py - R * 0.2f, h + R * 0.1f, std::max(0.8f / z, R * 0.05f), Rgb(60, 60, 66));
    if (b.staffed) { float wx, wy, vx, vy; NearSide(px, py, R * 0.62f, -R * 0.2f, wx, wy); NearSide(px, py, R * 0.62f, R * 0.25f, vx, vy); Worker(wx, wy, vx, vy, h + R * 0.16f, 0.7f, z); }
}

// Ice drill: a small derrick over the ice with a red heater drum and a puff of steam
static void DrawIceDrillTile(const App& a, const Building& b, float px, float py, float h, float z) {
    (void)a;
    bool running = b.staffed && b.target >= 0 && !b.tankFull;
    Color red = Rgb(200, 80, 60), mast = Rgb(230, 200, 70);
    float t = (float)GetTime();
    Cylinder(px, py, R * 0.78f, h - R * 0.02f, h + R * 0.12f, Rgb(84, 90, 102), Rgb(112, 118, 130), 14);   // pad
    Cylinder(px + R * 0.28f, py + R * 0.18f, R * 0.26f, h + R * 0.12f, h + R * 0.7f, red, Shade(red, 1.2f), 12);  // heater drum
    Dome(px + R * 0.28f, py + R * 0.18f, R * 0.26f, h + R * 0.7f, R * 0.12f, Shade(red, 0.9f), Shade(red, 0.7f), 0.6f / z);
    float top = h + R * 1.5f, lw = std::max(0.8f / z, R * 0.05f);  // derrick: three legs to a crown
    float cx = px - R * 0.2f, cy = py - R * 0.15f;
    for (int k = 0; k < 3; k++) {
        float ang = 0.4f + k * 2 * PI / 3;
        Line3(cx + std::cos(ang) * R * 0.4f, cy + std::sin(ang) * R * 0.4f, h + R * 0.12f, cx, cy, top, lw, mast);
    }
    float spin = running ? t * 4 : 0;  // the drill string turns while it works
    Line3(cx, cy, top, cx, cy, h + R * 0.05f, std::max(1.0f / z, R * 0.08f), Rgb(90, 94, 104));
    Line3(cx - std::cos(spin) * R * 0.15f, cy - std::sin(spin) * R * 0.15f, h + R * 0.5f, cx + std::cos(spin) * R * 0.15f, cy + std::sin(spin) * R * 0.15f, h + R * 0.5f, lw, Rgb(60, 60, 66));
    if (running)
        for (int s2 = 0; s2 < 2; s2++) {
            float ph = std::fmod(t * 0.7f + s2 / 2.0f, 1.0f);
            DrawCircleV(Proj(px + R * 0.28f - ph * R * 0.2f, py + R * 0.18f - ph * R * 0.15f, h + R * (0.95f + ph * 1.0f)), R * (0.12f + ph * 0.22f), Rgb(235, 240, 245, (int)(160 * (1 - ph))));
        }
    if (b.staffed) { float wx, wy, vx, vy; NearSide(px, py, R * 0.62f, -R * 0.3f, wx, wy); NearSide(px, py, R * 0.62f, R * 0.15f, vx, vy); Worker(wx, wy, vx, vy, h + R * 0.12f, 0.4f, z); }
}

static void DrawTankTile(const App& a, const Building& b, int tile, float px, float py, float h, float z) {
    int k = FootIndex(a.game, b, tile);
    float fill = (float)b.water / b.WaterCap();
    float r = k == 0 ? R * 0.82f : R * 0.66f, ht = k == 0 ? R * 1.9f : R * 1.4f;
    Color shell = Rgb(214, 226, 238);
    Cylinder(px, py, r, h, h + ht, shell, Shade(shell, 1.05f), 18);
    HazardRing(px, py, r * 1.01f, h, h + R * 0.1f, 18);
    // blue band showing the water level
    if (fill > 0) Cylinder(px, py, r * 1.01f, h + ht * 0.08f, h + ht * (0.08f + 0.84f * fill), Rgb(60, 140, 230), Rgb(60, 140, 230), 18);
    Cylinder(px, py, r * 1.04f, h + ht - R * 0.04f, h + ht, Rgb(110, 114, 124), Rgb(110, 114, 124), 18);  // catwalk
    Dome(px, py, r, h + ht, R * 0.3f, shell, Rgb(150, 170, 190), 0.6f / z);
    {   // ladder on the side facing the viewer
        float lx = px + gV.s * r * 1.03f, ly = py + gV.c * r * 1.03f, tx = gV.c, ty = -gV.s, lw = std::max(0.5f / z, R * 0.018f);
        for (float o : {-0.06f, 0.06f}) Line3(lx + tx * R * o, ly + ty * R * o, h, lx + tx * R * o, ly + ty * R * o, h + ht, lw, Rgb(90, 94, 104));
        for (float hh = R * 0.15f; hh < ht; hh += R * 0.15f) Line3(lx - tx * R * 0.06f, ly - ty * R * 0.06f, h + hh, lx + tx * R * 0.06f, ly + ty * R * 0.06f, h + hh, lw, Rgb(90, 94, 104));
    }
}

// Greenhouse: a long glass vault over growing beds (one segment per tile)
static void DrawGreenhouseTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    Color frame = Rgb(150, 160, 170), bed = Rgb(70, 52, 40);
    bool growing = a.game.buildings.size() && std::string(a.game.GreenhouseStatus((int)(&b - &a.game.buildings[0]))).empty();
    float len = COLW * 1.02f;  // segments touch along the row
    float ang = b.rot * PI / 3;  // the vault runs along the turned row
    RoundBox(px, py, ang, len, R * 1.25f, R * 0.1f, h, h + R * 0.18f, frame, Shade(frame, 1.1f));
    RoundBox(px, py, ang, len * 0.96f, R * 1.05f, R * 0.08f, h + R * 0.18f, h + R * 0.26f, bed, bed);
    // plants: rows of green dots, fuller when it is growing
    Color leaf = growing ? Rgb(90, 200, 80) : Rgb(120, 140, 80);
    for (int r = -1; r <= 1; r++)
        for (int k = -1; k <= 1; k++)
            DrawCircleV(Proj(px + k * R * 0.42f, py + r * R * 0.32f, h + R * (0.32f + 0.1f * b.progress)), std::max(1.0f / z, R * (0.1f + 0.05f * b.progress)), leaf);
    // stepped glass arch (lighter towards the ridge)
    // translucent glass, so the plants show through
    RoundBox(px, py, ang, len, R * 1.15f, R * 0.12f, h + R * 0.26f, h + R * 0.55f, Rgb(120, 190, 175, 150), Rgb(150, 220, 200, 120));
    RoundBox(px, py, ang, len, R * 0.85f, R * 0.12f, h + R * 0.55f, h + R * 0.78f, Rgb(140, 205, 190, 160), Rgb(160, 225, 210, 130));
    RoundBox(px, py, ang, len, R * 0.45f, R * 0.12f, h + R * 0.78f, h + R * 0.9f, Rgb(170, 225, 210, 190), Rgb(215, 245, 235, 200));
    if (growing) for (int k = -1; k <= 1; k++) {  // grow lights under the glass
        Vector2 gl = Proj(px + k * R * 0.42f * std::cos(ang), py + k * R * 0.42f * std::sin(ang), h + R * 0.72f);
        DrawCircleV(gl, R * (gSun < 0.25f ? 0.22f : 0.1f), Rgb(230, 120, 255, gSun < 0.25f ? 60 : 40));
        DrawCircleV(gl, std::max(0.6f / z, R * 0.03f), Rgb(250, 200, 255));
    }
    if (i == 0 && j == 0) {
        Scrubber(px - R * 0.4f * std::cos(ang), py - R * 0.4f * std::sin(ang), h + R * 0.9f, z);
    }
    if (j == 1 && (i == 1 || i == 3)) {  // harvest crates and a gardener on the near side
        float cx2, cy2, vx, vy; NearSide(px, py, R * 0.78f, 0, cx2, cy2);
        if (i == 1) Crates(cx2, cy2, ang, h, 6, z);
        else if (b.staffed) { NearSide(px, py, R * 0.78f, -R * 0.4f, cx2, cy2); NearSide(px, py, R * 0.78f, R * 0.4f, vx, vy); Worker(cx2, cy2, vx, vy, h, b.y * 0.5f, z); }
    }
}

// Food storage: insulated silos with conical roofs on a loading platform
static void DrawFoodStoreTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    Color shell = Rgb(236, 226, 200), band = Rgb(110, 170, 80), roof = Rgb(200, 120, 60);
    RoundBox(px, py, b.rot * PI / 3, COLW * 1.0f, R * 1.3f, R * 0.15f, h, h + R * 0.15f, Rgb(120, 110, 96), Rgb(150, 140, 124));
    float r = (i == 1 && j == 0) ? R * 0.7f : R * 0.55f, ht = (i == 1 && j == 0) ? R * 2.2f : R * 1.6f;
    // shell with a green band near the top (stacked so no inner disc shows)
    Cylinder(px, py, r, h + R * 0.15f, h + ht * 0.72f, shell, shell, 16);
    Cylinder(px, py, r, h + ht * 0.72f, h + ht * 0.82f, band, band, 16);
    Cylinder(px, py, r, h + ht * 0.82f, h + ht, shell, Shade(shell, 1.05f), 16);
    Portholes(px, py, r, h + ht * 0.5f, 6, R * 0.035f, Rgb(70, 80, 92), z);  // inspection hatches
    if (i == 0 && j == 1) { float cx2, cy2; NearSide(px, py, R * 0.7f, 0, cx2, cy2); Crates(cx2, cy2, b.rot * PI / 3, h + R * 0.15f, 9, z); }
    // conical roof made of shrinking rings
    for (int k = 0; k < 4; k++) {
        float t0 = k / 4.0f;
        Cylinder(px, py, r * (1 - t0 * 0.85f), h + ht + R * 0.12f * k, h + ht + R * 0.12f * (k + 1), Shade(roof, 0.9f + 0.05f * k), Shade(roof, 1.1f), 16);
    }
    (void)a; (void)z;
}

// Living quarters: a central hub with a dome, ringed by habitat pods with lit windows
static void DrawQuartersTile(const App& a, const Building& b, int k, int x, int y, float px, float py, float h, float z) {
    Color shell = Rgb(232, 228, 218), lit = b.residents > 0 ? Rgb(255, 214, 120) : Rgb(70, 80, 92), tube = Rgb(180, 176, 168);
    if (k == 0) {
        Cylinder(px, py, R * 0.7f, h, h + R * 1.2f, Rgb(214, 208, 196), Rgb(214, 208, 196), 16);
        Cylinder(px, py, R * 0.72f, h + R * 0.7f, h + R * 0.85f, lit, lit, 16);
        Mullions(px, py, R * 0.72f, h + R * 0.7f, h + R * 0.85f, 16, z);
        Portholes(px, py, R * 0.7f, h + R * 0.4f, 12, R * 0.04f, lit, z);
        HazardRing(px, py, R * 0.71f, h, h + R * 0.12f, 16);
        Dome(px, py, R * 0.7f, h + R * 1.2f, R * 0.5f, Rgb(170, 140, 200), Rgb(120, 100, 150), 0.6f / z);
        Cylinder(px, py, R * 0.05f, h + R * 1.7f, h + R * 2.4f, Rgb(120, 120, 130), Rgb(120, 120, 130), 6);  // mast
        bool on = std::fmod((float)GetTime(), 1.4f) < 0.25f;
        DrawCircleV(Proj(px, py, h + R * 2.45f), std::max(1.0f / z, R * (on ? 0.09f : 0.05f)), on ? Rgb(255, 90, 70) : Rgb(140, 50, 40));
        if (on) DrawCircleV(Proj(px, py, h + R * 2.45f), R * 0.25f, Rgb(255, 90, 70, 50));
        return;
    }
    // tube toward the hub
    int fx, fy;
    { std::vector<int> fp; a.game.Footprint(b.type, b.x, b.y, fp, b.rot); fx = fp[0] % a.map.W; fy = fp[0] / a.map.W; }
    float hx = PlanX(fx, fy), hy = PlanY(fy);
    float ang = std::atan2(hy - py, hx - px);
    if (DepthOf(hx, hy) < DepthOf(px, py))
        { RoundBox((px + hx) / 2, (py + hy) / 2, ang, COLW * 0.6f, R * 0.32f, R * 0.14f, h, h + R * 0.32f, tube, Shade(tube, 1.1f)); TubeSeals(px, py, hx, hy, R * 0.32f, h, h + R * 0.32f); }
    Cylinder(px, py, R * 0.6f, h, h + R * 0.55f, shell, shell, 14);
    Cylinder(px, py, R * 0.61f, h + R * 0.25f, h + R * 0.38f, lit, lit, 14);
    Mullions(px, py, R * 0.61f, h + R * 0.25f, h + R * 0.38f, 14, z);
    Cylinder(px, py, R * 0.6f, h + R * 0.38f, h + R * 0.55f, shell, Shade(shell, 1.05f), 14);
    Dome(px, py, R * 0.6f, h + R * 0.55f, R * 0.3f, shell, Rgb(180, 170, 190), 0.5f / z);
    if (k == 2) Scrubber(px, py, h + R * 0.82f, z);
    if (k == 4) Dish(px, py, h + R * 0.8f, R * 0.22f, 2.2f, z);
    if (k == 5 && b.residents > 0) {  // someone heading out to work
        float wx, wy, vx, vy; NearSide(px, py, R * 0.75f, -R * 0.35f, wx, wy); NearSide(px, py, R * 0.75f, R * 0.35f, vx, vy);
        Worker(wx, wy, vx, vy, h, b.x * 0.3f, z);
    }
    if (DepthOf(hx, hy) >= DepthOf(px, py))
        { RoundBox((px + hx) / 2, (py + hy) / 2, ang, COLW * 0.6f, R * 0.32f, R * 0.14f, h, h + R * 0.32f, tube, Shade(tube, 1.1f)); TubeSeals(px, py, hx, hy, R * 0.32f, h, h + R * 0.32f); }
    (void)x; (void)y;
}

// ---- power plants, storage and industry
static void DrawSolarTile(const App& a, const Building& b, float px, float py, float h, float z) {
    float sun = a.game.Sun();
    Cylinder(px, py, R * 0.12f, h, h + R * 0.45f, Rgb(110, 114, 124), Rgb(90, 94, 104), 8);
    {   // inverter cabinet with a status light, cabled to the post
        float ix, iy; NearSide(px, py, R * 0.55f, R * 0.45f, ix, iy);
        RoundBox(ix, iy, 0.2f, R * 0.2f, R * 0.14f, R * 0.02f, h, h + R * 0.22f, Rgb(200, 204, 210), Rgb(220, 224, 228));
        DrawCircleV(Proj(ix, iy, h + R * 0.24f), std::max(0.5f / z, R * 0.025f), sun > 0.05f ? Rgb(90, 240, 120) : Rgb(240, 170, 60));
        Line3(ix, iy, h + R * 0.02f, px, py, h + R * 0.02f, std::max(0.5f / z, R * 0.02f), Rgb(40, 40, 46));
    }
    // tilted panel: low front, high back
    Vector2 q[4] = {Proj(px - R * 0.75f, py + R * 0.5f, h + R * 0.35f), Proj(px + R * 0.75f, py + R * 0.5f, h + R * 0.35f),
                    Proj(px + R * 0.75f, py - R * 0.5f, h + R * 0.8f), Proj(px - R * 0.75f, py - R * 0.5f, h + R * 0.8f)};
    Color cell = Rgb((unsigned char)(30 + 40 * sun), (unsigned char)(50 + 60 * sun), (unsigned char)(110 + 90 * sun));
    if (gTex) {
        Color lc = Lift(cell);
        TexBegin(4);
        rlColor4ub(lc.r, lc.g, lc.b, 255);
        TV(q[0], AU(TX_SOLAR, 16), AV(TX_SOLAR, 112)); TV(q[1], AU(TX_SOLAR, 208), AV(TX_SOLAR, 112));
        TV(q[2], AU(TX_SOLAR, 208), AV(TX_SOLAR, 16)); TV(q[3], AU(TX_SOLAR, 16), AV(TX_SOLAR, 16));
        TexEnd();
    } else Poly(q, 4, cell);
    for (int k = 0; k < 4; k++) DrawLineEx(q[k], q[(k + 1) % 4], std::max(0.8f / z, R * 0.04f), Rgb(170, 180, 200));
    DrawLineEx(Vector2{(q[0].x + q[1].x) / 2, (q[0].y + q[1].y) / 2}, Vector2{(q[2].x + q[3].x) / 2, (q[2].y + q[3].y) / 2}, std::max(0.6f / z, R * 0.03f), Rgb(140, 150, 175));
    (void)b;
}
static void DrawBatteryTile(const App& a, const Building& b, float px, float py, float h, float z) {
    float f = b.charge / BATTERY_CAP;
    RoundBox(px, py, b.rot * PI / 3, R * 1.1f, R * 0.8f, R * 0.12f, h, h + R * 0.8f, Rgb(70, 78, 90), Rgb(100, 110, 124));
    BoxWindows(px, py, b.rot * PI / 3, R * 1.1f, R * 0.8f, h + R * 0.1f, R * 0.55f, R * 0.1f, Rgb(56, 62, 72), z);  // cooling fins
    BoxWindows(px, py, b.rot * PI / 3, R * 1.1f, R * 0.8f, h + R * 0.68f, R * 0.06f, R * 0.5f, HAZ_YELLOW, z);  // high-voltage signs
    RoundBox(px, py, b.rot * PI / 3, R * 0.8f * std::max(0.05f, f), R * 0.3f, R * 0.06f, h + R * 0.8f, h + R * 0.86f,
             f > 0.2f ? Rgb(110, 230, 120) : Rgb(240, 120, 80), f > 0.2f ? Rgb(150, 250, 160) : Rgb(250, 160, 120));
    (void)a; (void)z;
}
static void DrawCombustionTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    bool on = b.output > 0;
    float t = (float)GetTime();
    if (i == 2 && j == 0) {  // chimney with smoke
        Cylinder(px, py, R * 0.3f, h, h + R * 2.8f, Rgb(120, 104, 96), Rgb(60, 54, 50), 12);
        if (on)
            for (int k = 0; k < 3; k++) {
                float ph = std::fmod(t * 0.5f + k / 3.0f, 1.0f);
                DrawCircleV(Proj(px + ph * R * 0.7f, py - ph * R * 0.3f, h + R * (3.0f + ph * 1.6f)), R * (0.2f + ph * 0.35f), Rgb(90, 88, 86, (int)(170 * (1 - ph))));
            }
    } else if (i == 1) {  // boiler hall with a fire door
        RoundBox(px, py, b.rot * PI / 3, R * 1.2f, R * 1.0f, R * 0.15f, h, h + R * 1.3f, Rgb(130, 90, 70), Rgb(160, 110, 86));
        BoxWindows(px, py, b.rot * PI / 3, R * 1.2f, R * 1.0f, h + R * 0.85f, R * 0.15f, R * 0.26f, WindowCol(on), z);
        RoofUnit(px, py, b.rot * PI / 3, h + R * 1.3f, z);
        if (j == 1 && on) { float wx, wy, vx, vy; NearSide(px, py, R * 0.8f, -R * 0.3f, wx, wy); NearSide(px, py, R * 0.8f, R * 0.3f, vx, vy); Worker(wx, wy, vx, vy, h, b.x * 0.9f, z); }
        if (on) DrawCircleV(Proj(px, py + R * 0.5f, h + R * 0.4f), R * 0.16f, Rgb(255, 150 + (int)(50 * std::sin(t * 7)), 40));
    } else {  // fuel bunker heaped with organics
        RoundBox(px, py, b.rot * PI / 3, R * 1.1f, R * 0.9f, R * 0.1f, h, h + R * 0.4f, Rgb(90, 80, 70), Rgb(110, 100, 90));
        Heap(px, py, R * 0.45f, h + R * 0.4f, R * 0.35f, Rgb(140, 160, 80), Rgb(100, 120, 60), 0.5f / z);
        float fx2 = px + std::cos(b.rot * PI / 3) * COLW * 0.7f, fy2 = py + std::sin(b.rot * PI / 3) * COLW * 0.7f;  // fuel belt to the hall
        Line3(px, py, h + R * 0.5f, fx2, fy2, h + R * 0.9f, std::max(0.8f / z, R * 0.09f), Rgb(60, 62, 70));
    }
    (void)a;
}
static void DrawWindTile(const App& a, const Building& b, float px, float py, float h, float z) {
    float top = h + R * 3.2f;
    Cylinder(px, py, R * 0.3f, h, h + R * 0.2f, Rgb(120, 124, 134), Rgb(150, 154, 164), 10);
    Cylinder(px, py, R * 0.16f, h + R * 0.2f, h + R * 0.55f, Rgb(225, 230, 236), Rgb(225, 230, 236), 10);  // service room with a hatch
    Portholes(px, py, R * 0.16f, h + R * 0.36f, 4, R * 0.035f, Rgb(70, 80, 92), z);
    Line3(px, py, h, px, py, top, std::max(1.2f / z, R * 0.12f), Rgb(225, 230, 236));
    float spin = (float)GetTime() * (0.5f + 4.0f * (b.output / WIND_PEAK));
    for (int k = 0; k < 3; k++) {
        float an = spin + k * 2 * PI / 3;
        Line3(px, py + R * 0.1f, top, px + std::cos(an) * R * 1.4f, py + R * 0.1f, top + std::sin(an) * R * 1.4f, std::max(1.0f / z, R * 0.09f), Rgb(240, 242, 246));
    }
    DrawCircleV(Proj(px, py + R * 0.1f, top), std::max(1.2f / z, R * 0.13f), Rgb(200, 205, 212));
}
static void DrawFissionTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    bool on = b.output > 0;
    float t = (float)GetTime();
    if (i == 1 && j == 1) {  // containment dome
        Cylinder(px, py, R * 0.85f, h, h + R * 1.0f, Rgb(210, 210, 200), Rgb(210, 210, 200), 18);
        HazardRing(px, py, R * 0.86f, h + R * 0.1f, h + R * 0.22f, 18);
        Portholes(px, py, R * 0.85f, h + R * 0.6f, 14, R * 0.04f, WindowCol(on), z);
        for (int k = -1; k <= 1; k += 2) {  // steam pipes to the cooling towers
            float ta = b.rot * PI / 3 - PI / 2 + k * 0.5f;
            PipeRun(px, py, px + std::cos(ta) * COLW * 0.9f, py + std::sin(ta) * COLW * 0.9f, h + R * 0.35f, Rgb(170, 172, 178), z);
        }
        Dome(px, py, R * 0.85f, h + R * 1.0f, R * 0.8f, Rgb(225, 225, 215), Rgb(160, 160, 150), 0.6f / z);
    } else if (j == 0 && i != 1) {  // cooling towers with steam
        float hs[5] = {0.0f, 0.6f, 1.2f, 1.8f, 2.4f}, rs[5] = {0.85f, 0.7f, 0.6f, 0.62f, 0.7f};
        for (int k = 0; k < 4; k++) Cylinder(px, py, R * rs[k], h + R * hs[k], h + R * hs[k + 1], Rgb(190, 192, 196), Rgb(120, 124, 130), 18);
        if (on)
            for (int k = 0; k < 3; k++) {
                float ph = std::fmod(t * 0.35f + k / 3.0f + i * 0.2f, 1.0f);
                DrawCircleV(Proj(px - ph * R * 0.4f, py - ph * R * 0.2f, h + R * (2.6f + ph * 1.8f)), R * (0.45f + ph * 0.5f), Rgb(240, 242, 246, (int)(160 * (1 - ph))));
            }
    } else {  // turbine halls
        RoundBox(px, py, b.rot * PI / 3, R * 1.2f, R * 0.95f, R * 0.12f, h, h + R * 0.7f, Rgb(150, 160, 120), Rgb(175, 185, 140));
        BoxWindows(px, py, b.rot * PI / 3, R * 1.2f, R * 0.95f, h + R * 0.4f, R * 0.13f, R * 0.25f, WindowCol(on), z);
        if (i == 0) RoofUnit(px, py, b.rot * PI / 3, h + R * 0.7f, z);
        else if (i == 2 && j == 2) Dish(px, py, h + R * 0.7f, R * 0.22f, 1.0f, z);
        if (i == 1 && j == 2 && on) { float wx, wy, vx, vy; NearSide(px, py, R * 0.75f, -R * 0.3f, wx, wy); NearSide(px, py, R * 0.75f, R * 0.3f, vx, vy); Worker(wx, wy, vx, vy, h, b.y * 0.6f, z); }
    }
    (void)a;
}
static void DrawFusionTile(const App& a, const Building& b, int k, float px, float py, float h, float z) {
    bool on = b.output > 0;
    float t = (float)GetTime();
    if (k == 0) {  // the tokamak: a ring glowing with plasma
        Cylinder(px, py, R * 0.95f, h, h + R * 0.9f, Rgb(120, 110, 140), Rgb(140, 130, 160), 20);
        Cylinder(px, py, R * 0.7f, h + R * 0.9f, h + R * 1.0f, on ? Rgb(255, 120, 255) : Rgb(80, 70, 90), on ? Rgb(255, 180, 255) : Rgb(80, 70, 90), 20);
        Cylinder(px, py, R * 0.35f, h + R * 0.9f, h + R * 1.05f, Rgb(120, 110, 140), Rgb(150, 140, 170), 14);
        if (on) for (int q = 0; q < 4; q++) {
            float an = t * 3 + q * PI / 2;
            DrawCircleV(Proj(px + std::cos(an) * R * 0.52f, py + std::sin(an) * R * 0.52f, h + R * 1.0f), std::max(1.0f / z, R * 0.09f), Rgb(255, 230, 255));
        }
        return;
    }
    {   // cryogenic line from each coil to the ring
        int fx, fy; std::vector<int> fp; a.game.Footprint(b.type, b.x, b.y, fp, b.rot); fx = fp[0] % a.map.W; fy = fp[0] / a.map.W;
        PipeRun(px, py, PlanX(fx, fy), PlanY(fy), h + R * 0.5f, Rgb(150, 200, 230), z);
    }
    Cylinder(px, py, R * 0.45f, h, h + R * 1.1f, Rgb(100, 90, 130), Rgb(130, 120, 160), 12);  // magnet coils
    Portholes(px, py, R * 0.45f, h + R * 0.85f, 8, R * 0.035f, on ? Rgb(160, 220, 255) : Rgb(60, 66, 80), z);
    Cylinder(px, py, R * 0.5f, h + R * 0.5f, h + R * 0.65f, Rgb(200, 150, 60), Rgb(220, 170, 80), 12);
    (void)a;
}
static void DrawLauncherTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    if (i == 1 && j == 1) {  // pad and the rocket being prepared (it grows on the pad)
        Cylinder(px, py, R * 0.9f, h, h + R * 0.25f, Rgb(110, 110, 118), Rgb(140, 140, 150), 18);
        float f = 0.25f + 0.75f * b.progress;
        float top = h + R * (0.25f + 3.2f * f);
        Cylinder(px, py, R * 0.32f, h + R * 0.25f, top, Rgb(235, 235, 240), Rgb(250, 250, 255), 14);
        Cylinder(px, py, R * 0.33f, h + R * 0.6f, h + R * 0.75f, Rgb(200, 60, 50), Rgb(200, 60, 50), 14);
        for (int k = 0; k < 4; k++) Cylinder(px, py, R * 0.32f * (1 - k / 4.0f), top + R * 0.15f * k, top + R * 0.15f * (k + 1), Rgb(200, 60, 50), Rgb(220, 80, 70), 14);
        return;
    }
    if (i == 2 && j == 1) {  // gantry tower
        for (float o : {-0.3f, 0.3f}) Line3(px + o * R, py, h, px + o * R, py, h + R * 3.6f, std::max(1.0f / z, R * 0.08f), Rgb(210, 90, 60));
        for (int k = 0; k < 6; k++) Line3(px - 0.3f * R, py, h + R * 0.6f * k, px + 0.3f * R, py, h + R * 0.6f * (k + 1), std::max(0.8f / z, R * 0.05f), Rgb(190, 80, 50));
        return;
    }
    bool bunker = !(i == 1 || j == 1);
    RoundBox(px, py, b.rot * PI / 3, R * 1.2f, R * 1.0f, R * 0.1f, h, h + R * (bunker ? 0.6f : 0.25f), Rgb(120, 122, 130), Rgb(150, 152, 160));
    if (bunker) {
        BoxWindows(px, py, b.rot * PI / 3, R * 1.2f, R * 1.0f, h + R * 0.35f, R * 0.12f, R * 0.3f, WindowCol(true), z);
        if (i == 0 && j == 0) { Cylinder(px - R * 0.25f, py, R * 0.22f, h + R * 0.6f, h + R * 1.3f, Rgb(230, 230, 236), Rgb(240, 240, 246), 12); Cylinder(px + R * 0.25f, py, R * 0.22f, h + R * 0.6f, h + R * 1.3f, Rgb(230, 230, 236), Rgb(240, 240, 246), 12); HazardRing(px - R * 0.25f, py, R * 0.225f, h + R * 1.1f, h + R * 1.16f, 12); HazardRing(px + R * 0.25f, py, R * 0.225f, h + R * 1.1f, h + R * 1.16f, 12); }
        else if (i == 2 && j == 2) LightMast(px, py, h + R * 0.6f, R * 1.4f, z);
        else if (i == 0 && j == 2) Dish(px, py, h + R * 0.6f, R * 0.25f, 0.6f, z);
        else RoofUnit(px, py, b.rot * PI / 3, h + R * 0.6f, z);
    }
    (void)a;
}
static void DrawConverterTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    bool on = b.staffed && b.why.empty();
    RoundBox(px, py, b.rot * PI / 3, R * 1.2f, R * 1.0f, R * 0.15f, h, h + R * 0.9f, Rgb(110, 100, 140), Rgb(140, 128, 170));
    BoxWindows(px, py, b.rot * PI / 3, R * 1.2f, R * 1.0f, h + R * 0.5f, R * 0.14f, R * 0.25f, WindowCol(on), z);
    if (!(i == 1 && j == 0)) RoofUnit(px + R * 0.1f, py, b.rot * PI / 3, h + R * 0.9f, z);
    if (i == 1 && j == 1 && on) { float wx, wy, vx, vy; NearSide(px, py, R * 0.75f, -R * 0.3f, wx, wy); NearSide(px, py, R * 0.75f, R * 0.3f, vx, vy); Worker(wx, wy, vx, vy, h, b.x * 0.4f, z); }
    if (i == 1 && j == 0) {  // the reaction chamber: a spinning ring of light
        Cylinder(px, py, R * 0.5f, h + R * 0.9f, h + R * 1.4f, Rgb(70, 60, 100), Rgb(90, 80, 130), 14);
        float t = (float)GetTime() * (on ? 4.0f : 0.3f);
        for (int k = 0; k < 6; k++) {
            float an = t + k * PI / 3;
            DrawCircleV(Proj(px + std::cos(an) * R * 0.6f, py + std::sin(an) * R * 0.6f, h + R * 1.2f), std::max(1.0f / z, R * 0.08f), on ? Rgb(200, 160, 255) : Rgb(90, 80, 110));
        }
    }
    (void)a;
}

// ------------------------------------------------------- production chain buildings
// Parts depot: a high-bay store; racks of crates in the parts' colours fill up with the stock
static void DrawDepotTile(const App& a, const Building& b, int bi, int i, int j, float px, float py, float h, float z) {
    const Game& g = a.game;
    float ang = b.rot * PI / 3;
    float fill = (float)g.GParts(bi, -1) / std::max<int64_t>(1, g.GPartCap(bi));
    Color wall = Rgb(150, 132, 108), roof = Rgb(176, 160, 132);
    if (j == 0) {  // the hall: tall, with a band of windows and a roller door
        RoundBox(px, py, ang, COLW * 1.02f, R * 1.2f, R * 0.08f, h, h + R * 1.1f, wall, roof);
        BoxWindows(px, py, ang, COLW * 1.02f, R * 1.2f, h + R * 0.75f, R * 0.12f, R * 0.3f, WindowCol(b.staffed), z);
        if (i == 0) RoofUnit(px, py, ang, h + R * 1.1f, z);
        if (i == 3) LightMast(px, py, h + R * 1.1f, R * 0.7f, z);
        return;
    }
    // the yard: open racks with crates, more of them as the depot fills
    RoundBox(px, py, ang, COLW * 1.0f, R * 1.2f, R * 0.05f, h, h + R * 0.08f, Rgb(110, 104, 96), Rgb(128, 122, 112));
    int levels = 3, shown = (int)std::lround(fill * levels * 2);
    float c = std::cos(ang), s = std::sin(ang);
    for (int side = -1; side <= 1; side += 2) {
        float rx = px - s * side * R * 0.3f, ry = py + c * side * R * 0.3f;
        for (float o : {-0.42f, 0.42f}) Line3(rx + c * o * R, ry + s * o * R, h, rx + c * o * R, ry + s * o * R, h + R * 1.0f, std::max(0.8f / z, R * 0.05f), Rgb(230, 150, 50));
        for (int l = 0; l < levels; l++) {
            float lh = h + R * (0.08f + 0.3f * l);
            RoundBox(rx, ry, ang, R * 0.9f, R * 0.3f, R * 0.01f, lh, lh + R * 0.03f, Rgb(200, 120, 40), Rgb(220, 140, 60));
            int k = l * 2 + (side > 0);
            if (k < shown) {
                Color col = PART_COL[(i * 3 + k + j) % P_COUNT];
                RoundBox(rx, ry, ang, R * 0.75f, R * 0.24f, R * 0.02f, lh + R * 0.03f, lh + R * 0.24f, Shade(col, 0.85f), col);
            }
        }
    }
    if (i == 1 && b.staffed) {  // a forklift worker
        float wx, wy, vx, vy; NearSide(px, py, R * 0.8f, -R * 0.4f, wx, wy); NearSide(px, py, R * 0.8f, R * 0.4f, vx, vy);
        Worker(wx, wy, vx, vy, h, b.x * 0.3f, z);
    }
}
// A factory hall tile with a saw-tooth roof (north lights), shared by the machine shops
static void SawtoothHall(float px, float py, float ang, float h, float ht, Color wall, Color roof, bool lit, float z) {
    RoundBox(px, py, ang, R * 1.3f, R * 1.15f, R * 0.06f, h, h + ht, wall, Shade(wall, 1.1f));
    BoxWindows(px, py, ang, R * 1.3f, R * 1.15f, h + ht * 0.45f, R * 0.12f, R * 0.28f, WindowCol(lit), z);
    float c = std::cos(ang), s = std::sin(ang);
    for (int k = -1; k <= 1; k++) {  // three teeth
        float ox = px + c * k * R * 0.4f, oy = py + s * k * R * 0.4f;
        RoundBox(ox, oy, ang, R * 0.36f, R * 1.1f, R * 0.02f, h + ht, h + ht + R * 0.22f, roof, Rgb(170, 210, 240));
    }
}
static void DrawShopTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    float ang = b.rot * PI / 3, t = (float)GetTime();
    bool on = b.staffed && b.job >= 0 && b.why.empty();
    Color accent = b.type == B_FABSHOP ? Rgb(220, 150, 80) : b.type == B_MECHSHOP ? Rgb(90, 140, 220) : Rgb(70, 200, 140);
    if (b.type == B_ELECSHOP) {  // a white clean room with a coloured light band and filtered air
        Color wall = Rgb(226, 232, 238);
        RoundBox(px, py, ang, R * 1.3f, R * 1.15f, R * 0.12f, h, h + R * 0.9f, wall, Rgb(240, 244, 248));
        RoundBox(px, py, ang, R * 1.32f, R * 1.17f, R * 0.12f, h + R * 0.42f, h + R * 0.55f, on ? Rgb(90, 230, 170) : Rgb(80, 110, 100), on ? Rgb(90, 230, 170) : Rgb(80, 110, 100));
        BoxWindows(px, py, ang, R * 1.3f, R * 1.15f, h + R * 0.12f, R * 0.12f, R * 0.32f, WindowCol(b.staffed), z);
        if (i == 1 && j == 0) {
            Cylinder(px, py, R * 0.05f, h + R * 0.9f, h + R * 1.9f, Rgb(140, 140, 150), Rgb(255, 80, 80), 6);  // antenna
            Dish(px + R * 0.3f, py, h + R * 0.9f, R * 0.22f, ang + 1.2f, z);
        } else Scrubber(px, py, h + R * 0.9f, z);
        if (i == 1 && j == 1 && b.staffed) { float wx, wy, vx, vy; NearSide(px, py, R * 0.8f, -R * 0.3f, wx, wy); NearSide(px, py, R * 0.8f, R * 0.3f, vx, vy); Worker(wx, wy, vx, vy, h, 0.6f, z); }
        return;
    }
    if (i == 1 && j == 1) {  // the main machine
        if (b.type == B_FABSHOP) {  // press tower; sparks from the welding line while it works
            SawtoothHall(px, py, ang, h, R * 0.7f, Rgb(170, 150, 130), Rgb(130, 120, 110), b.staffed, z);
            RoundBox(px, py, ang, R * 0.55f, R * 0.55f, R * 0.05f, h + R * 0.7f, h + R * 1.6f, accent, Shade(accent, 1.2f));
            float ram = on ? 0.15f * (0.5f + 0.5f * std::sin(t * 5)) : 0;
            RoundBox(px, py, ang, R * 0.7f, R * 0.25f, R * 0.03f, h + R * (1.6f - ram), h + R * (1.75f - ram), Rgb(80, 80, 90), Rgb(110, 110, 120));
            HazardRing(px, py, R * 0.4f, h + R * 1.3f, h + R * 1.4f, 12);
            if (on) for (int k = 0; k < 5; k++) {
                float ph = std::fmod(t * 1.7f + k * 0.21f, 1.0f), an = k * 1.3f + t;
                DrawCircleV(Proj(px + std::cos(an) * R * 0.5f * ph, py + std::sin(an) * R * 0.5f * ph, h + R * (0.75f + 0.5f * ph)), std::max(0.6f / z, R * 0.04f), Rgb(255, 220, 120, (int)(255 * (1 - ph))));
            }
        } else {  // a big turning flywheel over the lathes
            SawtoothHall(px, py, ang, h, R * 0.7f, Rgb(120, 132, 150), Rgb(100, 110, 128), b.staffed, z);
            float sp = on ? t * 2.5f : 0;
            float cx = px, cy = py, wh = h + R * 1.25f;
            for (int k = 0; k < 10; k++) {
                float a0 = sp + k * PI / 5, a1 = a0 + PI / 5;
                float c = std::cos(ang), s = std::sin(ang);
                Line3(cx + c * std::cos(a0) * R * 0.5f, cy + s * std::cos(a0) * R * 0.5f, wh + std::sin(a0) * R * 0.5f,
                      cx + c * std::cos(a1) * R * 0.5f, cy + s * std::cos(a1) * R * 0.5f, wh + std::sin(a1) * R * 0.5f, std::max(1.0f / z, R * 0.1f), accent);
                if (k % 2 == 0) Line3(cx, cy, wh, cx + c * std::cos(a0) * R * 0.5f, cy + s * std::cos(a0) * R * 0.5f, wh + std::sin(a0) * R * 0.5f, std::max(0.6f / z, R * 0.04f), Shade(accent, 0.7f));
            }
        }
        return;
    }
    Color wall = b.type == B_FABSHOP ? Rgb(170, 150, 130) : Rgb(120, 132, 150), roof = b.type == B_FABSHOP ? Rgb(130, 120, 110) : Rgb(100, 110, 128);
    if (j == 0 && i == 0) {  // a chimney (fabrication) or a cooling tower (mechanical)
        SawtoothHall(px, py, ang, h, R * 0.55f, wall, roof, b.staffed, z);
        if (b.type == B_FABSHOP) {
            Cylinder(px, py, R * 0.18f, h + R * 0.55f, h + R * 2.0f, Rgb(118, 112, 108), Rgb(60, 56, 54), 10);
            if (on) for (int k = 0; k < 3; k++) {
                float ph = std::fmod(t * 0.5f + k / 3.0f, 1.0f);
                DrawCircleV(Proj(px + ph * R * 0.5f, py - ph * R * 0.2f, h + R * (2.1f + ph * 1.2f)), R * (0.14f + ph * 0.24f), Rgb(190, 190, 195, (int)(140 * (1 - ph))));
            }
        } else {
            Cylinder(px, py, R * 0.4f, h + R * 0.55f, h + R * 1.3f, Rgb(170, 176, 186), Rgb(110, 116, 126), 14);
            RoofUnit(px, py, ang, h + R * 1.3f, z);
        }
        return;
    }
    SawtoothHall(px, py, ang, h, R * 0.55f, wall, roof, b.staffed, z);
    if (j == 2 && i == 2) { float cx2, cy2; NearSide(px, py, R * 0.75f, 0, cx2, cy2); Crates(cx2, cy2, 0.4f, h, b.x + 2, z); }
    if (j == 2 && i == 0 && b.staffed) { float wx, wy, vx, vy; NearSide(px, py, R * 0.8f, -R * 0.35f, wx, wy); NearSide(px, py, R * 0.8f, R * 0.35f, vx, vy); Worker(wx, wy, vx, vy, h, b.y * 0.5f, z); }
}
// Assembly plant: a long hall, a gantry crane over the middle row, and the vehicle being built
// growing on the line in front of the big door
static void DrawAssemblyTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    float ang = b.rot * PI / 3, t = (float)GetTime();
    bool on = b.staffed && b.job >= 0 && b.why.empty();
    Color wall = Rgb(200, 190, 160), roof = Rgb(150, 140, 120);
    if (j != 1) {  // the two halls
        RoundBox(px, py, ang, COLW * 1.02f, R * 1.2f, R * 0.06f, h, h + R * 1.0f, wall, Shade(wall, 1.08f));
        BoxWindows(px, py, ang, COLW * 1.02f, R * 1.2f, h + R * 0.6f, R * 0.12f, R * 0.3f, WindowCol(b.staffed), z);
        RoundBox(px, py, ang, COLW * 0.9f, R * 0.9f, R * 0.08f, h + R * 1.0f, h + R * 1.15f, roof, Shade(roof, 1.15f));
        if (i == 0 && j == 0) RoofUnit(px, py, ang, h + R * 1.15f, z);
        if (i == 3 && j == 2) Dish(px, py, h + R * 1.15f, R * 0.22f, ang + 0.5f, z);
        if (i == 2 && j == 0) LightMast(px, py, h + R * 1.15f, R * 0.8f, z);
        return;
    }
    // the line: a concrete floor, rails and the gantry
    RoundBox(px, py, ang, COLW * 1.02f, R * 1.3f, R * 0.04f, h, h + R * 0.1f, Rgb(140, 140, 136), Rgb(160, 160, 154));
    float c = std::cos(ang), s = std::sin(ang);
    for (int side = -1; side <= 1; side += 2)
        Line3(px - c * COLW * 0.5f - s * side * R * 0.5f, py - s * COLW * 0.5f + c * side * R * 0.5f, h + R * 0.12f,
              px + c * COLW * 0.5f - s * side * R * 0.5f, py + s * COLW * 0.5f + c * side * R * 0.5f, h + R * 0.12f, std::max(0.8f / z, R * 0.05f), Rgb(90, 92, 100));
    if (i == 0 || i == 3) {  // gantry legs
        for (int side = -1; side <= 1; side += 2)
            Line3(px - s * side * R * 0.6f, py + c * side * R * 0.6f, h, px - s * side * R * 0.6f, py + c * side * R * 0.6f, h + R * 1.5f, std::max(1.0f / z, R * 0.09f), HAZ_YELLOW);
    }
    // the crane beam travels with the work
    float bx = -1.5f + 3.0f * b.progress;
    if ((int)std::lround(bx + 1.5f) == i) {
        RoundBox(px, py, ang + PI / 2, R * 1.3f, R * 0.15f, R * 0.02f, h + R * 1.45f, h + R * 1.6f, HAZ_YELLOW, Shade(HAZ_YELLOW, 1.15f));
        if (on) Line3(px, py, h + R * 1.45f, px, py, h + R * (0.9f + 0.1f * std::sin(t * 2)), std::max(0.6f / z, R * 0.03f), Rgb(60, 60, 66));
    }
    if (i == 1 || i == 2) {  // the vehicle on the line: a chassis, then wheels, then the cabin
        if (b.job < 0) return;
        float p = b.progress;
        Color body = b.job % 16 == U_HARVESTER ? HAZ_YELLOW : b.job % 16 == U_GRADER ? Rgb(230, 140, 40) : Rgb(236, 238, 242);
        if (i == 1) {
            RoundBox(px, py, ang, R * 1.0f, R * 0.6f, R * 0.05f, h + R * 0.25f, h + R * 0.4f, Rgb(80, 84, 94), Rgb(100, 104, 114));
            if (p > 0.3f) for (int side = -1; side <= 1; side += 2) Cylinder(px - s * side * R * 0.38f, py + c * side * R * 0.38f, R * 0.2f, h + R * 0.12f, h + R * 0.45f, Rgb(40, 40, 44), Rgb(70, 70, 76), 10);
        } else if (p > 0.6f) {
            RoundBox(px, py, ang, R * 0.8f, R * 0.6f, R * 0.12f, h + R * 0.3f, h + R * (0.3f + 0.6f * std::min(1.0f, (p - 0.6f) / 0.4f)), body, Shade(body, 1.1f));
        }
        if (on && i == 2) { float wx, wy, vx, vy; NearSide(px, py, R * 0.9f, -R * 0.3f, wx, wy); NearSide(px, py, R * 0.9f, R * 0.3f, vx, vy); Worker(wx, wy, vx, vy, h + R * 0.1f, 0.4f, z); }
    }
}

// University: an observatory tower in the middle, lecture halls on the corners, a green courtyard between
static void DrawUniversityTile(const App& a, const Building& b, int i, int j, float px, float py, float h, float z) {
    Color wall = Rgb(206, 212, 226), roof = Rgb(92, 110, 160), glass = b.staffed && b.target >= 0 ? Rgb(150, 210, 255) : Rgb(80, 92, 110);
    float ang = b.rot * PI / 3;
    if (i == 1 && j == 1) {  // observatory
        Cylinder(px, py, R * 0.75f, h, h + R * 0.35f, Rgb(150, 156, 170), Rgb(170, 176, 190), 16);
        Cylinder(px, py, R * 0.55f, h + R * 0.35f, h + R * 1.6f, wall, wall, 16);
        Cylinder(px, py, R * 0.56f, h + R * 1.0f, h + R * 1.15f, glass, glass, 16);
        Dome(px, py, R * 0.58f, h + R * 1.6f, R * 0.55f, Rgb(190, 196, 210), Rgb(110, 120, 140), 0.6f / z);
        float t = (float)GetTime() * 0.15f;  // the telescope slit turns slowly
        Line3(px, py, h + R * 2.12f, px + std::cos(t) * R * 0.5f, py + std::sin(t) * R * 0.5f, h + R * 1.75f, std::max(1.0f / z, R * 0.1f), Rgb(40, 46, 60));
        return;
    }
    if (i != 1 && j != 1) {  // lecture halls with a sloped blue roof and lit windows
        RoundBox(px, py, ang, R * 1.3f, R * 1.1f, R * 0.12f, h, h + R * 0.75f, wall, wall);
        RoundBox(px, py, ang, R * 1.32f, R * 1.12f, R * 0.12f, h + R * 0.38f, h + R * 0.5f, wall, wall);
        BoxWindows(px, py, ang, R * 1.32f, R * 1.12f, h + R * 0.39f, R * 0.1f, R * 0.18f, WindowCol(b.staffed), z);
        BoxWindows(px, py, ang, R * 1.3f, R * 1.1f, h + R * 0.12f, R * 0.12f, R * 0.3f, WindowCol(b.staffed), z);
        RoundBox(px, py, ang, R * 1.3f, R * 1.1f, R * 0.12f, h + R * 0.5f, h + R * 0.75f, wall, wall);
        RoundBox(px, py, ang, R * 1.0f, R * 0.8f, R * 0.1f, h + R * 0.75f, h + R * 0.95f, roof, Shade(roof, 1.2f));
        if (i == 2 && j == 0) Cylinder(px, py, R * 0.05f, h + R * 0.95f, h + R * 1.8f, Rgb(120, 120, 130), Rgb(255, 80, 80), 6);  // antenna
        if (i == 2 && j == 2) Dish(px, py, h + R * 0.95f, R * 0.25f, ang + 0.7f, z);
        if (i == 0 && j == 0) RoofUnit(px, py, ang, h + R * 0.95f, z);
        if (i == 0 && j == 2 && b.staffed) { float wx, wy, vx, vy; NearSide(px, py, R * 0.8f, -R * 0.35f, wx, wy); NearSide(px, py, R * 0.8f, R * 0.35f, vx, vy); Worker(wx, wy, vx, vy, h, 0.3f, z); Worker(vx, vy, wx, wy, h, 1.1f, z); }
        return;
    }
    // courtyard: paving, a path and small trees
    RoundBox(px, py, ang, COLW * 1.0f, R * 1.3f, R * 0.1f, h, h + R * 0.08f, Rgb(120, 150, 100), Rgb(110, 160, 90));
    RoundBox(px, py, ang + PI / 2, R * 0.3f, COLW * 0.9f, R * 0.05f, h + R * 0.08f, h + R * 0.1f, Rgb(190, 186, 170), Rgb(200, 196, 180));
    for (int k = -1; k <= 1; k += 2) {
        float tx = px + std::cos(ang) * k * R * 0.45f, ty = py + std::sin(ang) * k * R * 0.45f;
        Cylinder(tx, ty, R * 0.05f, h + R * 0.08f, h + R * 0.4f, Rgb(110, 80, 50), Rgb(110, 80, 50), 6);
        Heap(tx, ty, R * 0.25f, h + R * 0.35f, R * 0.3f, Rgb(70, 160, 80), Rgb(50, 120, 60), 0.4f / z);
    }
    // the garden breathes its own air: a glass geodesic dome over it
    Cylinder(px, py, R * 0.78f, h + R * 0.08f, h + R * 0.16f, Rgb(120, 126, 140), Rgb(120, 126, 140), 14);
    Dome(px, py, R * 0.78f, h + R * 0.16f, R * 0.62f, Rgb(170, 220, 240, 70), Rgb(200, 215, 230, 200), 0.5f / z);
}

// Second pass: every building tile and unit, sorted back to front.
static int SurfFor(int type) {
    switch (type) {
        case B_WAREHOUSE: case B_FOODSTORE: case B_GREENHOUSE: return TX_CORRUGATED;
        case B_QUARTERS: case B_UNIVERSITY: case B_COMBUSTION: case B_FISSION: case B_LAUNCHER: case B_ASSEMBLY: return TX_CONCRETE;
        case B_DEPOT: case B_MECHSHOP: return TX_CORRUGATED;
        default: return TX_PLATE;
    }
}
// Level marks that grow with research. Each level adds something, on top of the colours
// (Grade), the height (gHScale) and the band around the base (tier colour: amber 2-3, cyan 4-6,
// violet 7-9, gold 10). Buildings, on their mast tile:
//   2 mast with a lamp per level   3 floodlight   4 junction box with status lights
//   5 dish   6 ground solar panel   7 halo on the mast   8 a drone circling   9 a second drone
//   and a shimmering shield   10 a light beam and a gold ring turning round the mast
static Color TierCol(int L) { return L >= 10 ? Rgb(255, 205, 80) : L >= 7 ? Rgb(214, 130, 255) : L >= 4 ? Rgb(90, 220, 255) : Rgb(255, 170, 60); }
static void Drone(float cx, float cy, float h, float phase, float rad, Color tc, float z) {
    float t = (float)GetTime() * 0.9f + phase;
    float dx = cx + std::cos(t) * rad, dy = cy + std::sin(t) * rad * 0.8f, dh = h + R * 0.12f * std::sin(t * 3);
    Vector2 sh = Proj(dx, dy, h - R * 1.2f);  // shadow on the ground below
    (void)sh;
    RoundBox(dx, dy, t, R * 0.22f, R * 0.22f, R * 0.05f, dh, dh + R * 0.07f, Rgb(70, 74, 86), Rgb(120, 126, 140));
    for (int k = 0; k < 4; k++) {
        float a = t + k * PI / 2 + PI / 4;
        Vector2 r = Proj(dx + std::cos(a) * R * 0.17f, dy + std::sin(a) * R * 0.17f, dh + R * 0.09f);
        DrawEllipse((int)r.x, (int)r.y, R * 0.08f, R * 0.08f * ISO, Rgb(200, 210, 225, 90));
    }
    DrawCircleV(Proj(dx, dy, dh + R * 0.03f), std::max(1.0f / z, R * 0.035f), tc);
}
static void LevelMast(float cx, float cy, float h, int L, float z) {
    if (L < 2) return;
    float ht = R * (0.9f + 0.2f * L), w = std::max(1.0f / z, R * 0.05f), t = (float)GetTime();
    Color tc = TierCol(L);
    float c2 = std::cos(cx * 0.37f), s2 = std::sin(cx * 0.37f);  // a fixed direction per building for the extras
    if (L >= 6) {  // ground solar panel, tilted to the sky
        float px = cx + c2 * R * 0.32f, py = cy + s2 * R * 0.32f, ph = h + R * 0.22f;
        Line3(px, py, h, px, py, ph, std::max(0.6f / z, R * 0.02f), Rgb(110, 114, 122));
        Vector2 q[4] = {Proj(px - s2 * R * 0.2f - c2 * R * 0.1f, py + c2 * R * 0.2f - s2 * R * 0.1f, ph - R * 0.04f),
                        Proj(px + s2 * R * 0.2f - c2 * R * 0.1f, py - c2 * R * 0.2f - s2 * R * 0.1f, ph - R * 0.04f),
                        Proj(px + s2 * R * 0.2f + c2 * R * 0.1f, py - c2 * R * 0.2f + s2 * R * 0.1f, ph + R * 0.08f),
                        Proj(px - s2 * R * 0.2f + c2 * R * 0.1f, py + c2 * R * 0.2f + s2 * R * 0.1f, ph + R * 0.08f)};
        Poly(q, 4, Rgb(40, 60, 110));
        for (int k = 0; k < 4; k++) DrawLineEx(q[k], q[(k + 1) % 4], std::max(0.5f / z, R * 0.01f), Rgb(170, 190, 220));
        DrawLineEx(Vector2{(q[0].x + q[1].x) / 2, (q[0].y + q[1].y) / 2}, Vector2{(q[2].x + q[3].x) / 2, (q[2].y + q[3].y) / 2}, std::max(0.4f / z, R * 0.008f), Rgb(120, 150, 200));
    }
    if (L >= 4) {  // junction box with status lights
        float bx = cx - c2 * R * 0.22f, by = cy - s2 * R * 0.22f;
        RoundBox(bx, by, cx, R * 0.16f, R * 0.12f, R * 0.02f, h, h + R * 0.2f, Rgb(84, 90, 104), Rgb(120, 128, 144));
        for (int k = 0; k < 3; k++) {
            bool on = std::fmod(t * 1.5f + k * 0.4f + cx, 1.2f) < 0.8f;
            DrawCircleV(Proj(bx, by, h + R * (0.06f + 0.045f * k)), std::max(0.7f / z, R * 0.022f), on ? (k == 2 ? tc : Rgb(120, 255, 140)) : Rgb(50, 60, 60));
        }
    }
    Cylinder(cx, cy, R * 0.09f, h, h + R * 0.12f, Rgb(90, 96, 108), Shade(tc, 0.8f), 8);
    Line3(cx, cy, h, cx, cy, h + ht, w, Rgb(150, 156, 170));
    if (L >= 3) {  // floodlight arm
        float fx = cx + s2 * R * 0.16f, fy = cy - c2 * R * 0.16f, fh = h + ht * 0.7f;
        Line3(cx, cy, fh, fx, fy, fh, std::max(0.7f / z, R * 0.025f), Rgb(140, 146, 158));
        Vector2 l = Proj(fx, fy, fh);
        DrawCircleV(l, std::max(1.0f / z, R * 0.05f), Rgb(255, 244, 210));
        if (gSun < 0.25f) { Vector2 g = Proj(fx, fy, h); DrawEllipse((int)g.x, (int)g.y, R * 0.9f, R * 0.9f * ISO, Rgb(255, 236, 190, 24)); }
    }
    if (L >= 5) Dish(cx + R * 0.1f, cy - R * 0.05f, h + ht * 0.45f, R * 0.13f, 0.6f + cx * 0.01f + (L >= 8 ? t * 0.3f : 0), z);
    for (int k = 0; k < L - 1; k++) {
        float hh = h + ht * (0.25f + 0.75f * k / std::max(1, L - 2));
        float pulse = 0.55f + 0.45f * std::sin(t * 3 - k * 0.7f + cx);
        DrawCircleV(Proj(cx, cy, hh), std::max(1.2f / z, R * 0.07f), Fade(tc, pulse));
    }
    Vector2 top = Proj(cx, cy, h + ht);
    if (L >= 7) { DrawCircleV(top, R * 0.2f, Fade(tc, 0.18f)); DrawCircleV(top, R * 0.1f, Fade(tc, 0.35f)); }
    if (L >= 8) Drone(cx, cy, h + ht * 0.85f, cx * 0.3f, R * 0.9f, tc, z);
    if (L >= 9) {
        Drone(cx, cy, h + ht * 0.6f, cx * 0.3f + PI, R * 1.1f, tc, z);
        Vector2 g = Proj(cx, cy, h);
        float sh = 0.5f + 0.5f * std::sin(t * 1.7f + cx);
        DrawEllipseLines((int)g.x, (int)g.y, R * 1.3f, R * 1.3f * ISO, Fade(tc, 0.25f + 0.2f * sh));
    }
    if (L >= 10) {
        DrawLineEx(top, Vector2{top.x, top.y - R * 3.0f}, R * 0.14f, Fade(tc, 0.16f));
        DrawLineEx(top, Vector2{top.x, top.y - R * 3.0f}, R * 0.05f, Fade(tc, 0.3f));
        for (int k = 0; k < 16; k++) {  // a gold ring turning round the mast
            float a0 = t * 0.8f + k * 2 * PI / 16, a1 = a0 + 2 * PI / 16 * 0.6f;
            DrawLineEx(Proj(cx + std::cos(a0) * R * 0.3f, cy + std::sin(a0) * R * 0.3f, h + ht * 0.92f),
                       Proj(cx + std::cos(a1) * R * 0.3f, cy + std::sin(a1) * R * 0.3f, h + ht * 0.92f), std::max(1.0f / z, R * 0.04f), Rgb(255, 214, 100));
        }
    }
}
// Vehicles: each level adds a detail.
//   2 antenna with a lamp   3 roof light bar   4 headlights and a faint under-glow   5 a stripe
//   in the tier colour along the side   6 a small radar turning   7 strong hover glow
//   8 rear thrusters   9 a shimmering shield   10 a gold ring
static void UnitTrim(float px, float py, float h, float ang, int L, float z, bool under) {
    if (L < 2) return;
    Color tc = TierCol(L);
    float c = std::cos(ang), s = std::sin(ang), t = (float)GetTime();
    if (under) {
        if (L >= 4) {  // under-glow: faint at 4-6, strong from 7
            Vector2 g = Proj(px, py, h);
            float pulse = 0.8f + 0.2f * std::sin(t * 2 + px), al = L >= 7 ? 1.0f : 0.55f;
            DrawEllipse((int)g.x, (int)g.y, R * 1.0f * pulse, R * 1.0f * pulse * ISO, Fade(tc, 0.18f * al));
            DrawEllipse((int)g.x, (int)g.y, R * 0.62f, R * 0.62f * ISO, Fade(tc, 0.24f * al));
        }
        return;
    }
    auto at = [&](float fwd, float side, float hh) { return Proj(px + c * fwd - s * side, py + s * fwd + c * side, hh); };
    bool frontNear = DepthOf(px + c * R, py + s * R) > DepthOf(px, py);
    float nearSide = DepthOf(px - s * R, py + c * R) > DepthOf(px, py) ? 1.0f : -1.0f;
    if (L >= 5) DrawLineEx(at(-R * 0.6f, nearSide * R * 0.3f, h + R * 0.3f), at(R * 0.5f, nearSide * R * 0.3f, h + R * 0.3f), std::max(1.0f / z, R * 0.045f), tc);
    if (L >= 8 && !frontNear)  // thrusters at the back
        for (float sd : {-0.18f, 0.18f}) {
            Vector2 e = at(-R * 0.85f, R * sd, h + R * 0.28f);
            float fl = 0.7f + 0.3f * std::sin(t * 23 + sd * 50 + px);
            DrawCircleV(e, R * 0.13f * fl, Fade(tc, 0.35f));
            DrawCircleV(e, std::max(1.0f / z, R * 0.05f), Rgb(255, 255, 255, 220));
        }
    float bx = px - c * R * 0.45f + s * R * 0.22f, by = py - s * R * 0.45f - c * R * 0.22f;
    float base = h + R * 0.55f, ht = R * (0.35f + 0.05f * L);
    Line3(bx, by, base, bx, by, base + ht, std::max(0.6f / z, R * 0.02f), Rgb(150, 154, 162));
    float pulse = 0.55f + 0.45f * std::sin(t * 4 + px);
    Vector2 tip = Proj(bx, by, base + ht);
    DrawCircleV(tip, R * 0.14f, Fade(tc, 0.25f * pulse));
    DrawCircleV(tip, std::max(1.1f / z, R * 0.065f), Fade(tc, 0.5f + 0.5f * pulse));
    if (L >= 3) {  // light bar on the roof: lamps sweeping left to right
        for (int k = 0; k < 4; k++) {
            float sd = (-0.15f + 0.1f * k) * R;
            bool on = (int)(t * 6 + px) % 4 == k;
            DrawCircleV(at(R * 0.1f, sd, h + R * 0.66f), std::max(0.9f / z, R * 0.035f), on ? tc : Shade(tc, 0.45f));
        }
    }
    if (L >= 6) {  // radar turning on a short post at the back
        float rx = px - c * R * 0.35f - s * R * 0.2f, ry = py - s * R * 0.35f + c * R * 0.2f, rh = h + R * 0.7f;
        float ra = t * 2.5f + px;
        DrawLineEx(Proj(rx - std::cos(ra) * R * 0.12f, ry - std::sin(ra) * R * 0.12f, rh), Proj(rx + std::cos(ra) * R * 0.12f, ry + std::sin(ra) * R * 0.12f, rh),
                   std::max(1.0f / z, R * 0.04f), Rgb(210, 216, 228));
    }
    if (L >= 4 && frontNear)  // headlights
        for (float sd : {-0.22f, 0.22f}) {
            Vector2 l = at(R * 0.8f, R * sd, h + R * 0.32f);
            DrawCircleV(l, std::max(1.0f / z, R * 0.05f), Rgb(235, 245, 255));
            DrawCircleV(l, R * 0.12f, Fade(tc, 0.25f));
        }
    if (L >= 9) {
        Vector2 sp = Proj(px, py, h + R * 0.35f);
        float sh = 0.5f + 0.5f * std::sin(t * 2.3f + px);
        DrawEllipseLines((int)sp.x, (int)sp.y, R * 1.05f, R * 1.05f * ISO, Fade(tc, 0.2f + 0.25f * sh));
        DrawEllipseLines((int)sp.x, (int)(sp.y - R * 0.12f), R * 0.95f, R * 0.95f * ISO, Fade(tc, 0.12f + 0.15f * sh));
    }
    if (L >= 10) {
        Vector2 sp = Proj(px, py, h + R * 0.62f);
        DrawEllipseLines((int)sp.x, (int)sp.y, R * 0.7f, R * 0.7f * ISO, Rgb(255, 210, 90));
    }
}
// ------------------------------------------------- pre-rendered sprites
// Buildings and vehicles come from the sprite library (assets/sprites) when it is loaded
// and the view stands on one of its 12 angles; otherwise they are drawn with triangles.
static bool gUseSprites = true;
static const char* SPRITE_ID[B_TYPE_COUNT] = {
    "ore_processor", "warehouse", "water_pump", "water_tanks", "greenhouse", "food_storage", "living_quarters",
    "university", "ice_boiler", "solar_array", "battery_bank", "combustion_plant", "wind_turbine", "fission_reactor",
    "fusion_reactor", "space_launcher", "material_converter", "parts_depot", "fabrication_shop", "mechanical_shop",
    "electronics_shop", "assembly_plant", "water_intake", "ice_drill"};
static const char* UNIT_SPRITE_ID[U_TYPE_COUNT] = {"harvester", "transport", "grader"};
// The view's sprite angle (0..11, 30 degree steps), or -1 between steps
static int ViewStep(const App& a) {
    float st = a.angle / (PI / 6);
    int k = (int)std::lround(st);
    if (std::fabs(st - k) > 0.01f) return -1;
    return ((k % 12) + 12) % 12;
}
// A levelled sprite: the level 1 picture, plus the layer of the highest level at or below
// `level` that the library has (levels above 1 are stored as layers over level 1).
struct LevelSprite { const SpriteSet* base = nullptr; const SpriteSet* band = nullptr; const SpriteSet* layer = nullptr; Color bandCol = WHITE; };
static Color TierCol(int L);
static LevelSprite FindLevelSprite(const char* id, int level, int variant, int frame) {
    LevelSprite s;
    s.base = SpriteFind(std::string(id) + "@1", variant, frame);
    if (!s.base) return s;
    if (level >= 2) {  // the pad's edge in the level's colour
        s.band = SpriteFind(std::string(id) + "@band", variant, frame);
        s.bandCol = TierCol(level);
    }
    for (int L = level; L >= 2; L--) {
        std::string key = std::string(id) + "@" + std::to_string(L);
        if (SpriteFrames(key) <= 0) continue;
        s.layer = SpriteFind(key, variant, frame);
        break;
    }
    return s;
}
static void DrawLevelSprite(const LevelSprite& s, Vector2 p) {
    float sc = R / SpritesPPU();
    SpriteDraw(*s.base, p, sc, WHITE);
    if (s.band) SpriteDraw(*s.band, p, sc, s.bandCol);
    if (s.layer) SpriteDraw(*s.layer, p, sc, WHITE);
}
static LevelSprite BuildingSprite(const App& a, const Building& b, int& cx, int& cy) {
    int k = ViewStep(a);
    if (!gUseSprites || !SpritesReady() || k < 0) return {};
    const BuildingSpec& bs = BSPEC[b.type];
    cx = bs.nAx > 0 ? b.x : b.x + bs.w / 2;
    cy = bs.nAx > 0 ? b.y : b.y + bs.h / 2;
    int variant = bs.nAx > 0 ? 0 : (cy & 1);
    return FindLevelSprite(SPRITE_ID[b.type], b.level, variant, (k + 2 * (((b.rot % 6) + 6) % 6)) % 12);
}
static LevelSprite UnitSprite(const App& a, const Unit& u, float facing) {
    int k = ViewStep(a);
    if (!gUseSprites || !SpritesReady() || k < 0) return {};
    int n = SpriteFrames(std::string(UNIT_SPRITE_ID[u.type]) + "@1");
    if (n <= 0) return {};
    float t = (facing + a.angle) / (2 * PI) * n;
    int f = (((int)std::lround(t)) % n + n) % n;
    return FindLevelSprite(UNIT_SPRITE_ID[u.type], u.level, 0, f);
}

// Animated points of the pre-rendered buildings (assets/sprites/hotspots.txt, made by
// art/dump_hotspots.py): smoke, steam, lights, the wind rotor... drawn over the sprite.
enum HotKind { HOT_SMOKE, HOT_STEAM, HOT_BLINK, HOT_BEACON, HOT_LAMP, HOT_ROTOR, HOT_PLASMA, HOT_SPARKS };
struct HotSpot { int kind; float x, y, z; };  // model units: hex radius = 1, Blender axes
static std::map<std::string, std::vector<HotSpot>> gHot;  // "id@level variant"
static bool gFxDemo = false, gFxNight = false;          // showcase: every effect on / night lights
static void HotspotsLoad(const std::string& path) {
    gHot.clear();
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return;
    static const char* names[] = {"smoke", "steam", "blink", "beacon", "lamp", "rotor", "plasma", "sparks"};
    char id[96], kind[16];
    int var;
    HotSpot h;
    char line[256];
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == '#' || std::sscanf(line, "%95s %d %15s %f %f %f", id, &var, kind, &h.x, &h.y, &h.z) != 6) continue;
        h.kind = -1;
        for (int k = 0; k < 8; k++) if (!std::strcmp(kind, names[k])) h.kind = k;
        if (h.kind >= 0) gHot[std::string(id) + " " + std::to_string(var)].push_back(h);
    }
    std::fclose(f);
}
static void DrawHotspots(const App& a, const Building& b, int cx, int cy, int variant) {
    if (gHot.empty()) return;
    const std::vector<HotSpot>* hs = nullptr;
    for (int L = b.level; L >= 1 && !hs; L--) {  // every level lists all of its points
        auto it = gHot.find(std::string(SPRITE_ID[b.type]) + "@" + std::to_string(L) + " " + std::to_string(variant));
        if (it != gHot.end()) hs = &it->second;
    }
    if (!hs) return;
    float z = a.cam.zoom, t = (float)GetTime(), ang = (((b.rot % 6) + 6) % 6) * PI / 3;
    float c = std::cos(ang), s = std::sin(ang), ox = PlanX(cx, cy), oy = PlanY(cy), oh = TileH(a, cx, cy);
    bool working = gFxDemo || !*a.game.StopReason(b) || b.output > 0;
    bool night = gFxNight || gSun < 0.25f;
    int n = 0;
    for (const HotSpot& p : *hs) {
        float mx = p.x * R, my = -p.y * R;
        float px = ox + mx * c - my * s, py = oy + mx * s + my * c, h = oh + p.z * R * 0.815f;
        float seed = (float)(n++) * 0.37f + cx * 0.13f;
        switch (p.kind) {
        case HOT_SMOKE:
        case HOT_STEAM: {
            if (!working) break;
            bool st = p.kind == HOT_STEAM;
            for (int k = 0; k < 3; k++) {
                float ph = std::fmod(t * (st ? 0.4f : 0.6f) + k / 3.0f + seed, 1.0f);
                Vector2 sp = Proj(px + ph * R * 0.5f, py - ph * R * 0.25f, h + R * (0.15f + ph * 1.5f));
                float r0 = st ? 0.3f : 0.16f;
                DrawCircleV(sp, R * (r0 + ph * 0.3f), st ? Rgb(238, 240, 244, (int)(160 * (1 - ph))) : Rgb(150, 146, 142, (int)(150 * (1 - ph))));
            }
            break;
        }
        case HOT_BLINK: {
            if (std::fmod(t + seed, 1.6f) > 0.35f) break;
            Vector2 q = Proj(px, py, h);
            DrawCircleV(q, R * 0.22f, Rgb(255, 60, 40, 70));
            DrawCircleV(q, std::max(1.0f / z, R * 0.07f), Rgb(255, 120, 100));
            break;
        }
        case HOT_BEACON: {  // level 10: a slow gold pulse
            float k = 0.5f + 0.5f * std::sin(t * 2.5f + seed);
            Vector2 q = Proj(px, py, h);
            DrawCircleV(q, R * (0.25f + 0.15f * k), Rgb(255, 210, 90, (int)(40 + 60 * k)));
            DrawCircleV(q, std::max(1.0f / z, R * 0.08f), Rgb(255, 235, 160));
            break;
        }
        case HOT_LAMP:  // floodlights at night
            if (night) {
                Vector2 q = Proj(px, py, h), g = Proj(px, py - R * 0.4f, oh);
                DrawEllipse((int)g.x, (int)g.y, R * 0.7f, R * 0.7f * ISO, Rgb(255, 236, 190, 30));
                DrawCircleV(q, R * 0.15f, Rgb(255, 240, 200, 120));
            }
            break;
        case HOT_ROTOR: {  // the wind turbine's blades, turning faster with more wind
            float spin = t * (0.5f + 4.0f * (b.output / WIND_PEAK)) + cx;
            float ax = -s, ay = c, len = R * 1.25f, w = std::max(1.0f / z, R * 0.09f);  // blade plane: across the nacelle
            for (int k = 0; k < 3; k++) {
                float an = spin + k * 2 * PI / 3, ca = std::cos(an), sa = std::sin(an);
                Line3(px, py, h, px + ax * ca * len, py + ay * ca * len, h + sa * len, w, Rgb(236, 238, 242));
                Line3(px + ax * ca * len * 0.7f, py + ay * ca * len * 0.7f, h + sa * len * 0.7f, px + ax * ca * len, py + ay * ca * len, h + sa * len, w, Rgb(210, 70, 50));
            }
            DrawCircleV(Proj(px, py, h), std::max(1.2f / z, R * 0.1f), Rgb(200, 204, 210));
            break;
        }
        case HOT_PLASMA: {
            if (!working) break;
            float k = 0.5f + 0.5f * std::sin(t * 4 + seed);
            DrawCircleV(Proj(px, py, h), R * (0.5f + 0.2f * k), Rgb(230, 130, 255, (int)(35 + 45 * k)));
            for (int q = 0; q < 4; q++) {
                float an = t * 3 + q * PI / 2;
                DrawCircleV(Proj(px + std::cos(an) * R * 0.4f, py + std::sin(an) * R * 0.4f, h), std::max(1.0f / z, R * 0.07f), Rgb(255, 230, 255));
            }
            break;
        }
        case HOT_SPARKS:
            if (!working) break;
            for (int q = 0; q < 4; q++) {
                float ph = std::fmod(t * 1.7f + q * 0.29f + seed, 1.0f);
                if (ph > 0.5f) continue;
                float an = q * 1.9f + std::floor(t * 1.7f + q * 0.29f) * 2.3f;
                Vector2 sp = Proj(px + std::cos(an) * ph * R * 0.5f, py + std::sin(an) * ph * R * 0.5f, h + ph * R * 0.4f - ph * ph * R * 0.6f);
                DrawCircleV(sp, std::max(0.8f / z, R * 0.04f), Rgb(255, 220, 120, (int)(255 * (1 - ph * 2))));
            }
            break;
        }
    }
}

// What a pre-rendered harvester or grader is doing, drawn around its sprite: dust behind it
// off road, ore or fill heaped in its bin, rock chips and dust while it digs, ore poured
// out at the processor, and earth rolling off the blade while it grades.
// Model axes: x forward, y to the left, z up (hex radius = 1); see art/models.py.
struct UnitFrame {
    float px, py, h, fx, fy, lx, ly;
    void At(float x, float y, float& ox, float& oy) const { ox = px + (fx * x + lx * y) * R; oy = py + (fy * x + ly * y) * R; }
    float H(float zm) const { return h + zm * R * 0.815f; }
};
static Color GroundColor(const Map& m, int x, int y) {
    if (x < 0 || y < 0 || x >= m.W || y >= m.H) return Rgb(160, 120, 85);
    int z = std::max(0, m.Top(x, y) - 1);
    return VoxColor(m, m.At(x, y, z), x, y, z);
}
static void UnitDust(const Game& g, const Map& m, const Unit& u, const UnitFrame& F, float z) {  // behind the sprite
    if (!u.Moving()) return;
    if (g.road[(size_t)u.y * m.W + u.x] && (u.pathPos >= u.path.size() || g.road[u.path[u.pathPos]])) return;  // no dust on roads
    float t = (float)GetTime();
    Color c = Mix(GroundColor(m, u.x, u.y), Rgb(235, 225, 210), 0.35f);
    float back = u.type == U_HARVESTER ? 0.6f : 0.55f;
    for (int k = 0; k < 5; k++) {
        float ph = std::fmod(t * 1.3f + k / 5.0f + u.id * 0.31f, 1.0f);
        float side = (k & 1) ? 0.32f : -0.32f, x, y;
        F.At(-back - ph * 0.9f, side * (1 + ph * 0.6f), x, y);
        DrawCircleV(Proj(x, y, F.H(0.1f + ph * 0.5f)), R * (0.12f + ph * 0.3f), Color{c.r, c.g, c.b, (unsigned char)(110 * (1 - ph))});
    }
    (void)z;
}
static void UnitWork(const Game& g, const Map& m, const Unit& u, const UnitFrame& F, float z) {  // over the sprite
    float t = (float)GetTime(), lw = 0.5f / z, x, y;
    if (u.type == U_HARVESTER) {
        int n = (int)u.ore.size();
        if (n > 0) {  // ore heaped in the bin
            float f = std::min(1.0f, n / (float)std::max(1, u.OreCap()));
            F.At(-0.2f, 0, x, y);
            Heap(x, y, R * (0.16f + 0.14f * f), F.H(0.82f), R * (0.06f + 0.16f * f), Rgb(150, 112, 80), Rgb(96, 70, 50), lw);
        }
        if (u.state == S_DIGGING) {
            Color c0 = GroundColor(m, u.digX >= 0 ? u.digX : u.x, u.digX >= 0 ? u.digY : u.y), c = Mix(c0, Rgb(235, 225, 210), 0.35f);
            float bx, by;
            F.At(1.45f, -0.16f, bx, by);
            for (int k = 0; k < 4; k++) {  // dust where the bucket bites
                float ph = std::fmod(t * 0.9f + k / 4.0f + u.id * 0.2f, 1.0f), dx, dy;
                F.At(1.45f + ph * 0.2f, -0.16f + (k - 1.5f) * 0.12f * ph, dx, dy);
                DrawCircleV(Proj(dx, dy, F.H(0.05f + ph * 0.45f)), R * (0.1f + ph * 0.22f), Color{c.r, c.g, c.b, (unsigned char)(160 * (1 - ph))});
            }
            for (int k = 0; k < 5; k++) {  // rock chips thrown from the bucket into the bin
                float ph = std::fmod(t * 1.1f + k / 5.0f, 1.0f), cx, cy;
                F.At(1.45f - ph * 1.6f, -0.16f + 0.16f * ph + (k - 2) * 0.04f, cx, cy);
                float hh = F.H(0.2f + 0.7f * ph + 1.6f * ph * (1 - ph));
                DrawCircleV(Proj(cx, cy, hh), std::max(0.8f / z, R * 0.055f), Shade(c0, 0.55f + 0.1f * (k % 3)));
            }
            (void)bx; (void)by;
        } else if (u.state == S_UNLOADING && n > 0) {  // ore poured out of the bin, over the side nearest the processor
            float tx = F.px, ty = F.py;
            if (u.bld >= 0 && u.bld < (int)g.buildings.size()) { const Building& b = g.buildings[u.bld]; tx = PlanX(b.x, b.y); ty = PlanY(b.y); }
            float dx = tx - F.px, dy = ty - F.py, d = std::sqrt(dx * dx + dy * dy);
            if (d > 1e-3f) { dx /= d; dy /= d; }
            F.At(-0.2f, 0, x, y);
            for (int k = 0; k < 6; k++) {
                float ph = std::fmod(t * 1.4f + k / 6.0f, 1.0f);
                float qx = x + dx * R * (0.3f + 0.6f * ph), qy = y + dy * R * (0.3f + 0.6f * ph);
                DrawCircleV(Proj(qx, qy, F.H(0.85f + 0.3f * ph - 1.1f * ph * ph)), std::max(0.8f / z, R * 0.06f), Rgb(150 + 10 * (k % 3), 112, 80));
            }
            DrawCircleV(Proj(x + dx * R * 0.9f, y + dy * R * 0.9f, F.h), R * 0.25f, Rgb(170, 140, 100, 60));
        }
    } else if (u.type == U_GRADER) {
        if (u.fill > 0) {  // earth carried in the back bin
            float f = std::min(1.0f, u.fill / (float)std::max(1, u.FillCap()));
            F.At(-0.6f, 0, x, y);
            Heap(x, y, R * (0.13f + 0.1f * f), F.H(0.76f), R * (0.05f + 0.14f * f), Rgb(160, 120, 85), Rgb(100, 76, 54), lw);
        }
        if (u.state == S_GRADING) {
            Color c = GroundColor(m, u.gradeX >= 0 ? u.gradeX : u.x, u.gradeX >= 0 ? u.gradeY : u.y), dc = Mix(c, Rgb(235, 225, 210), 0.35f);
            float k0 = 0.5f + 0.5f * std::sin(t * 2.2f + u.id);
            F.At(0.98f, 0, x, y);  // the berm pushed ahead of the blade
            Heap(x, y, R * (0.22f + 0.06f * k0), F.H(0.0f), R * (0.1f + 0.05f * k0), Shade(c, 0.95f), Shade(c, 0.6f), lw);
            for (int k = 0; k < 6; k++) {  // clods rolling off the blade ends
                float ph = std::fmod(t * 1.2f + k / 6.0f + u.id * 0.17f, 1.0f), side = (k & 1) ? 1.0f : -1.0f, cx, cy;
                F.At(0.85f + 0.15f * ph, side * (0.5f + 0.35f * ph), cx, cy);
                DrawCircleV(Proj(cx, cy, F.H(0.25f * (1 - ph) + 0.15f * ph * (1 - ph))), std::max(0.7f / z, R * 0.05f), Shade(c, 0.7f + 0.1f * (k % 3)));
            }
            for (int k = 0; k < 3; k++) {  // dust
                float ph = std::fmod(t * 0.8f + k / 3.0f, 1.0f), dx, dy;
                F.At(0.9f + ph * 0.3f, (k - 1) * 0.35f, dx, dy);
                DrawCircleV(Proj(dx, dy, F.H(0.1f + ph * 0.5f)), R * (0.12f + ph * 0.25f), Color{dc.r, dc.g, dc.b, (unsigned char)(130 * (1 - ph))});
            }
        }
    }
}

static void DrawObjects(App& a, Rectangle view) {
    gSun = a.playing ? a.game.Sun() : 1.0f;
    const Map& m = a.map;
    Game& g = a.game;
    float z = a.cam.zoom;
    if (R * z < 2.5f) return;
    Vector2 w0 = GetScreenToWorld2D(Vector2{view.x, view.y}, a.cam);
    Vector2 w1 = GetScreenToWorld2D(Vector2{view.x + view.width, view.y + view.height}, a.cam);
    struct Obj { float depth; int kind; int id; };  // kind 0 = building tile (id = tile), 1 = unit
    std::vector<Obj> objs;
    std::vector<int> mastTile(g.buildings.size(), -1);  // the nearest tile of each building: its level mast
    for (size_t bi = 0; bi < g.buildings.size(); bi++) {
        const Building& b = g.buildings[bi];
        if (!b.alive) continue;
        std::vector<int> fp;
        g.Footprint(b.type, b.x, b.y, fp, b.rot);
        float best = -1e9f;
        for (int t : fp) { float d = DepthOf(PlanX(t % m.W, t / m.W), PlanY(t / m.W)); if (d > best) { best = d; mastTile[bi] = t; } }
        int scx, scy;
        if (BuildingSprite(a, b, scx, scy).base) {  // one sprite for the whole building, sorted by its nearest tile
            Vector2 c = TileTop(a, scx, scy);
            if (c.x < w0.x - 8 * R || c.x > w1.x + 8 * R || c.y < w0.y - 8 * R || c.y > w1.y + 8 * R) continue;
            objs.push_back({best, 3, (int)bi});
            continue;
        }
        for (int t : fp) {
            int x = t % m.W, y = t / m.W;
            Vector2 c = TileTop(a, x, y);
            if (c.x < w0.x - 3 * R || c.x > w1.x + 3 * R || c.y < w0.y - 3 * R || c.y > w1.y + 4 * R) continue;
            objs.push_back({DepthOf(PlanX(x, y), PlanY(y)), 0, t});
        }
    }
    for (size_t si = 0; si < g.sites.size(); si++) {  // building sites: scaffolding
        const Site& st = g.sites[si];
        if (st.kind != SITE_BUILDING) continue;
        std::vector<int> fp;
        if (!g.Footprint(st.type, st.x, st.y, fp, st.rot)) continue;
        for (int t : fp) {
            int x = t % m.W, y = t / m.W;
            Vector2 c = TileTop(a, x, y);
            if (c.x < w0.x - 3 * R || c.x > w1.x + 3 * R || c.y < w0.y - 3 * R || c.y > w1.y + 4 * R) continue;
            objs.push_back({DepthOf(PlanX(x, y), PlanY(y)), 2, t});
        }
    }
    for (size_t ui = 0; ui < g.units.size(); ui++) {
        const Unit& u = g.units[ui];
        if (!u.alive) continue;
        Vector2 p = UnitPlan(a, u, nullptr);
        objs.push_back({DepthOf(p.x, p.y) + 0.1f, 1, (int)ui});
    }
    std::sort(objs.begin(), objs.end(), [](const Obj& l, const Obj& r) { return l.depth < r.depth; });
    if (a.facing.size() < g.units.size()) a.facing.resize(g.units.size(), 0.0f);
    for (const Obj& o : objs) {
        if (o.kind == 3) {  // pre-rendered building
            const Building& b = g.buildings[o.id];
            int cx, cy;
            LevelSprite ls = BuildingSprite(a, b, cx, cy);
            if (ls.base) { DrawLevelSprite(ls, TileTop(a, cx, cy)); DrawHotspots(a, b, cx, cy, BSPEC[b.type].nAx > 0 ? 0 : (cy & 1)); }
            continue;
        }
        gSurf = o.kind == 2 ? TX_CONCRETE : o.kind == 1 ? TX_HULL : SurfFor(g.buildings[g.occ[o.id]].type);
        if (o.kind == 2) {  // scaffolding: a frame that rises as the work goes on
            int x = o.id % m.W, y = o.id / m.W;
            int si = g.SiteAt(x, y, SM_BUILDING);
            if (si < 0) continue;
            const Site& st = g.sites[si];
            float h = TileH(a, x, y), px = PlanX(x, y), py = PlanY(y);
            float done = st.Done(), top = h + R * (0.25f + 1.1f * done);
            Color frame = st.active ? Rgb(240, 180, 60) : Rgb(150, 130, 90), pad = PadColor(st.type);
            Cylinder(px, py, R * 0.8f, h, h + R * 0.12f, Shade(pad, 0.8f), pad, 6);
            if (done > 0.02f) RoundBox(px, py, 0.5f, R * 1.0f, R * 0.85f, R * 0.1f, h + R * 0.12f, top, Fade(Shade(pad, 1.1f), 0.75f), Fade(Shade(pad, 1.35f), 0.85f));
            for (int k = 0; k < 4; k++) {  // corner poles
                float ang = 0.5f + k * PI / 2, qx = px + std::cos(ang) * R * 0.6f, qy = py + std::sin(ang) * R * 0.6f;
                Line3(qx, qy, h, qx, qy, top + R * 0.25f, std::max(1.0f / z, R * 0.06f), frame);
            }
            continue;
        }
        if (o.kind == 0) {
            int x = o.id % m.W, y = o.id / m.W, bi = g.occ[o.id];
            const Building& b = g.buildings[bi];
            float h = TileH(a, x, y);
            int fk = FootIndex(g, b, o.id), fw = std::max(1, BSPEC[b.type].w);
            int fi = fk % fw, fj = fk / fw;  // position in the unturned rectangle
            // airlocks on the building's outer edges where a road arrives: the far ones
            // before the building, the near ones after it
            int locks[6], nl = 0;
            bool lockable = b.type != B_SOLAR && b.type != B_BATTERY && b.type != B_WIND && b.type != B_TANK;
            for (int e = 0; lockable && e < 6; e++) {
                int nx, ny;
                if (!EdgeNeighbour(m, x, y, e, nx, ny)) continue;
                size_t ni = (size_t)ny * m.W + nx;
                if (g.road[ni] && g.occ[ni] != bi) { locks[nl++] = e; break; }  // one airlock per tile is enough
            }
            auto drawLocks = [&](bool nearSide) {
                for (int k = 0; k < nl; k++) {
                    int nx, ny;
                    EdgeNeighbour(m, x, y, locks[k], nx, ny);
                    float px = PlanX(x, y), py = PlanY(y), qx = PlanX(nx, ny), qy = PlanY(ny);
                    if ((DepthOf(qx, qy) > DepthOf(px, py)) != nearSide) continue;
                    float ang = std::atan2(qy - py, qx - px), sz = b.type == B_WAREHOUSE ? 1.2f : 1.0f;
                    float d = COLW * 0.5f - R * 0.42f * sz * 0.9f;
                    Airlock(px + std::cos(ang) * d, py + std::sin(ang) * d, ang, h, sz, Rgb(200, 204, 212), z);
                }
            };
            gGradeLevel = b.level;
            gHBase = h; gHScale = 1.0f + 0.045f * (b.level - 1);   // level 10: 40% taller
            if (b.level >= 2) {  // a band in the tier's colour around the base of every tile
                Color tc = TierCol(b.level);
                int keepS = gSurf; gSurf = -1; int keepG = gGradeLevel; gGradeLevel = 0;
                Cylinder(PlanX(x, y), PlanY(y), R * 0.86f, h, h + R * (0.05f + 0.012f * b.level), Shade(tc, 0.75f), tc, 6);
                if (b.level >= 3) {  // a lamp on the band of every tile, blinking in turn
                    float lx, ly;
                    NearSide(PlanX(x, y), PlanY(y), R * 0.84f, 0, lx, ly);
                    bool on = std::fmod((float)GetTime() * 1.3f + (x * 7 + y * 3) * 0.13f, 1.0f) < 0.5f;
                    DrawCircleV(Proj(lx, ly, h + R * 0.06f), std::max(0.8f / z, R * 0.035f), on ? Rgb(255, 250, 230) : Shade(tc, 0.6f));
                }
                gSurf = keepS; gGradeLevel = keepG;
            }
            if (b.level >= 7) HexOutlineAt(TileTop(a, x, y), Fade(TierCol(b.level), 0.45f), std::max(1.2f / z, R * 0.05f));  // glowing foundation
            drawLocks(false);
            if (b.type == B_PROCESSOR) DrawFoundryTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_PUMP) DrawPumpTile(a, b, o.id, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_BOILER) DrawBoilerTile(a, b, o.id, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_INTAKE) DrawIntakeTile(a, b, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_ICEDRILL) DrawIceDrillTile(a, b, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_SOLAR) DrawSolarTile(a, b, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_BATTERY) DrawBatteryTile(a, b, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_COMBUSTION) DrawCombustionTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_WIND) DrawWindTile(a, b, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_FISSION) DrawFissionTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_FUSION) DrawFusionTile(a, b, fk, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_LAUNCHER) DrawLauncherTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_CONVERTER) DrawConverterTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_TANK) DrawTankTile(a, b, o.id, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_GREENHOUSE) DrawGreenhouseTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_FOODSTORE) DrawFoodStoreTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_QUARTERS) DrawQuartersTile(a, b, fk, x, y, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_UNIVERSITY) DrawUniversityTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_DEPOT) DrawDepotTile(a, b, bi, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (IsShop(b.type)) DrawShopTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else if (b.type == B_ASSEMBLY) DrawAssemblyTile(a, b, fi, fj, PlanX(x, y), PlanY(y), h, z);
            else DrawWarehouseTile(a, b, bi, fi, fj, x, y, PlanX(x, y), PlanY(y), h, z);
            drawLocks(true);
            gGradeLevel = 0; gHScale = 1;
            if (o.id == mastTile[bi] && b.level >= 2) {
                float mx, my;
                NearSide(PlanX(x, y), PlanY(y), R * 0.78f, R * 0.48f, mx, my);
                LevelMast(mx, my, h, b.level, z);
            }
        } else {
            const Unit& u = g.units[o.id];
            float h;
            Vector2 p = UnitPlan(a, u, &h);
            // face the direction of travel, or the dig target
            float& f = a.facing[o.id];
            if (u.Moving()) {
                int n = u.path[u.pathPos];
                f = std::atan2(PlanY(n / m.W) - PlanY(u.y), PlanX(n % m.W, n / m.W) - PlanX(u.x, u.y));
            } else if (u.type == U_HARVESTER && u.digX >= 0 && u.state == S_DIGGING) {
                f = std::atan2(PlanY(u.digY) - PlanY(u.y), PlanX(u.digX, u.digY) - PlanX(u.x, u.y));
            } else if (u.type == U_GRADER && u.gradeX >= 0 && u.state == S_GRADING) {
                f = std::atan2(PlanY(u.gradeY) - PlanY(u.y), PlanX(u.gradeX, u.gradeY) - PlanX(u.x, u.y));
            }
            LevelSprite ls = UnitSprite(a, u, f);
            if (ls.base) {  // pre-rendered vehicle (its shadow is in the sprite)
                UnitFrame F{p.x, p.y, h, std::cos(f), std::sin(f), std::sin(f), -std::cos(f)};
                UnitDust(g, m, u, F, z);
                float shake = (u.state == S_DIGGING || u.state == S_GRADING) ? std::sin((float)GetTime() * 31 + u.id) * R * 0.025f : 0;
                Vector2 sp = Proj(p.x, p.y, h);
                DrawLevelSprite(ls, Vector2{sp.x + shake, sp.y});
                UnitWork(g, m, u, F, z);
                continue;
            }
            {  // soft shadow under the unit
                Vector2 sp = Proj(p.x, p.y, h);
                DrawEllipse((int)sp.x, (int)sp.y, R * 0.85f, R * 0.85f * ISO, Rgb(0, 0, 0, 50));
                DrawEllipse((int)sp.x, (int)sp.y, R * 0.6f, R * 0.6f * ISO, Rgb(0, 0, 0, 40));
            }
            UnitTrim(p.x, p.y, h, f, u.level, z, true);
            gGradeLevel = u.level;
            gHBase = h; gHScale = 1.0f + 0.03f * (u.level - 1);
            if (u.type == U_HARVESTER) DrawHarvester(a, u, p.x, p.y, h, f, z, o.id == a.selUnit);
            else if (u.type == U_GRADER) DrawGrader(a, u, p.x, p.y, h, f, z, o.id == a.selUnit);
            else DrawTruck(a, u, p.x, p.y, h, f, z, o.id == a.selUnit);
            gGradeLevel = 0; gHScale = 1;
            UnitTrim(p.x, p.y, h, f, u.level, z, false);
        }
    }
    gSurf = -1;
    PrepareHex();
    // the selected building's border, drawn over its sprite (the sprite's pad hides the one on the ground)
    for (int bi : {a.selBld, a.selUnit >= 0 ? g.units[a.selUnit].pref : -1}) {
        if (bi < 0 || bi >= (int)g.buildings.size() || !g.buildings[bi].alive) continue;
        int cx, cy;
        if (!BuildingSprite(a, g.buildings[bi], cx, cy).base) continue;
        std::vector<int> fp;
        g.Footprint(g.buildings[bi].type, g.buildings[bi].x, g.buildings[bi].y, fp, g.buildings[bi].rot);
        for (int t : fp) {
            int x = t % m.W, y = t / m.W;
            Vector2 c = TileTop(a, x, y);
            for (int i = 0; i < 6; i++) {
                int nx, ny;
                if (EdgeNeighbour(m, x, y, i, nx, ny) && g.occ[(size_t)ny * m.W + nx] == bi) continue;
                int j = (i + 1) % 6;
                DrawLineEx(Vector2{c.x + gCX[i] * 0.97f, c.y + gCY[i] * 0.97f}, Vector2{c.x + gCX[j] * 0.97f, c.y + gCY[j] * 0.97f},
                           std::max(1.5f / z, R * 0.1f), UI_ACCENT);
            }
        }
    }
    // harvester dig targets
    for (size_t i = 0; i < g.units.size(); i++) {
        const Unit& u = g.units[i];
        if (!u.alive || u.type != U_HARVESTER || u.digX < 0) continue;
        HexOutlineAt(TileTop(a, u.digX, u.digY), Rgb(255, 110, 70, (int)i == a.selUnit ? 255 : 110), 2 / z);
    }
    // grader areas: tiles still off the target height in orange, level ones in green
    for (size_t i = 0; i < g.units.size(); i++) {
        const Unit& u = g.units[i];
        if (!u.alive || u.type != U_GRADER || u.gradeX < 0) continue;
        int al = (int)i == a.selUnit ? 255 : 110;
        for (int y = u.gradeY - u.gradeR; y <= u.gradeY + u.gradeR; y++)
            for (int x = u.gradeX - u.gradeR - 1; x <= u.gradeX + u.gradeR + 1; x++) {
                if (x < 0 || y < 0 || x >= m.W || y >= m.H || HexDist(x, y, u.gradeX, u.gradeY) > u.gradeR) continue;
                bool ok = m.GroundHeight(x, y) == u.gradeH;
                HexOutlineAt(TileTop(a, x, y), ok ? Rgb(120, 220, 120, al) : Rgb(255, 160, 60, al), 1.6f / z);
            }
    }
    // the selected transport's pickup facility
    if (a.selUnit >= 0 && g.units[a.selUnit].alive && g.units[a.selUnit].pickup >= 0) {
        const Building& pb = g.buildings[g.units[a.selUnit].pickup];
        std::vector<int> fp;
        g.Footprint(pb.type, pb.x, pb.y, fp, pb.rot);
        for (int t : fp) HexOutlineAt(TileTop(a, t % m.W, t / m.W), UI_ACCENT, 2.5f / z);
    }
    // building placement preview
    if (ToolBuilding(a.tool) >= 0) {
        int tx, ty;
        if (PickTile(a, GetScreenToWorld2D(GetMousePosition(), a.cam), tx, ty)) {
            int type = ToolBuilding(a.tool);
            int ax, ay;
            Game::AnchorFor(type, tx, ty, ax, ay);
            bool ok = g.setup ? g.CanPlaceKit(ax, ay, a.placeRot).empty() : g.CanPlaceBuilding(type, ax, ay, a.placeRot, ToolLevel(a, a.tool)).empty();
            std::vector<int> fp;
            g.Footprint(type, ax, ay, fp, a.placeRot);
            for (int t : fp) HexOutlineAt(TileTop(a, t % m.W, t / m.W), ok ? Rgb(120, 240, 120) : Rgb(240, 80, 70), 2.5f / z);
        }
    }
    if (ToolUnit(a.tool) >= 0 && g.setup) {  // a starting vehicle
        int tx, ty;
        if (PickTile(a, GetScreenToWorld2D(GetMousePosition(), a.cam), tx, ty))
            HexOutlineAt(TileTop(a, tx, ty), g.CanPlaceKit(tx, ty, 0).empty() ? Rgb(120, 240, 120) : Rgb(240, 80, 70), 2.5f / z);
    }
}

// Labels and warning marks, in screen space (after EndMode2D)
static void DrawObjectLabels(App& a) {
    Game& g = a.game;
    float z = a.cam.zoom;
    for (size_t bi = 0; bi < g.buildings.size(); bi++) {
        const Building& b = g.buildings[bi];
        if (!b.alive || R * z < 7) continue;
        if (!a.showLabels && (int)bi != a.selBld) continue;  // labels off: only the selected building keeps its own
        std::vector<int> fp;
        g.Footprint(b.type, b.x, b.y, fp, b.rot);
        int cx = 0, cy = 0;
        if (BSPEC[b.type].nAx > 0) { cx = fp[0] % a.map.W; cy = fp[0] / a.map.W; }
        else { cx = b.x + BSPEC[b.type].w / 2; cy = b.y + BSPEC[b.type].h / 2; }
        Vector2 p = GetWorldToScreen2D(Proj(PlanX(cx, cy), PlanY(cy), TileH(a, cx, cy) + R * 3.2f), a.cam);
        int num = 0;
        for (size_t k = 0; k <= bi; k++) if (g.buildings[k].alive && g.buildings[k].type == b.type) num++;
        const char* label = b.level > 1 ? TextFormat("%s #%d  L%d", BuildingLabel(b.type), num, b.level) : TextFormat("%s #%d", BuildingLabel(b.type), num);
        float fs = 15;
        float tw = Measure(label, (int)fs);
        DrawRectangleRounded(Rectangle{p.x - tw / 2 - 8, p.y - 2, tw + 16, fs + 6}, 0.5f, 6, Rgb(10, 12, 18, 170));
        Txt(label, (int)(p.x - tw / 2), (int)p.y, (int)fs, Shade(EdgeColor(b.type), 1.1f));
        float fill = b.type == B_TANK ? (float)b.water / b.WaterCap() : IsWaterSource(b.type) ? (b.target >= 0 && !b.tankFull ? 1.0f : 0.0f)
                   : b.type == B_FOODSTORE ? (float)b.food / b.FoodCap() : b.type == B_GREENHOUSE ? (float)b.food / GH_FOOD_CAP
                   : b.type == B_QUARTERS ? (float)b.residents / b.Homes()
                   : b.type == B_UNIVERSITY ? (g.research >= 0 ? g.techPoints[g.research] / TECH[g.research].cost : 0.0f)
                   : b.Cap() > 0 ? (float)b.Total() / b.Cap() : 0.0f;
        if (!b.staffed) {  // no workers or no power: it does nothing
            const char* st = !b.crew ? (b.staffOn ? TextFormat("no workers (needs %d)", BSPEC[b.type].staff) : "staffing off")
                           : !b.powerOn ? "power off" : TextFormat("no power (needs %.0f kW)", b.PowerUse());
            Txt(st, (int)(p.x - Measure(st, 12) / 2), (int)(p.y + fs + 12), 12, Rgb(250, 120, 100));
        } else if (IsShop(b.type) && !b.prodOn) {
            const char* st = "production off";
            Txt(st, (int)(p.x - Measure(st, 12) / 2), (int)(p.y + fs + 12), 12, Rgb(240, 180, 90));
        } else if (b.type == B_QUARTERS) {
            const char* st = g.QuartersStatus((int)bi);
            bool bad = strstr(st, "No food") || strstr(st, "No water");
            const char* t2 = TextFormat("%d / %d people%s", b.residents, b.Homes(), bad ? (strstr(st, "food") ? " - no food!" : " - no water!") : "");
            Txt(t2, (int)(p.x - Measure(t2, 12) / 2), (int)(p.y + fs + 12), 12, bad ? Rgb(250, 120, 100) : Rgb(220, 200, 250));
        }
        if (b.type == B_GREENHOUSE && b.staffed) {  // growing or what it lacks
            const char* st = g.GreenhouseStatus((int)bi);
            bool grow = !*st;
            if (!grow) st = strstr(st, "water") ? "needs water" : strstr(st, "organics") ? "needs organics" : strstr(st, "nitrates") ? "needs nitrates" : strstr(st, "workers") ? "no workers" : "food full";
            else st = "growing";
            Txt(st, (int)(p.x - Measure(st, 12) / 2), (int)(p.y + fs + 12), 12, grow ? Rgb(130, 220, 130) : Rgb(250, 140, 110));
        }
        if (b.type == B_UNIVERSITY && b.staffed) {
            const char* st = g.UniversityStatus((int)bi);
            bool ok = !*st;
            st = ok ? TextFormat("researching %s", TECH[g.research].name) : b.target < 0 ? "no road to living quarters" : "idle: press K";
            Txt(st, (int)(p.x - Measure(st, 12) / 2), (int)(p.y + fs + 12), 12, ok ? Rgb(150, 200, 255) : Rgb(250, 140, 110));
        }
        if (IsPlant(b.type) && b.crew) {  // power plants: output or why not
            const char* st = b.output > 0 ? TextFormat("%.0f kW", b.output) : b.why.c_str();
            Txt(st, (int)(p.x - Measure(st, 12) / 2), (int)(p.y + fs + 6), 12, b.output > 0 ? Rgb(130, 220, 130) : Rgb(250, 140, 110));
            continue;
        }
        if (b.type == B_BATTERY) fill = b.charge / BATTERY_CAP;
        if (b.type == B_LAUNCHER || b.type == B_CONVERTER || b.type == B_ASSEMBLY) fill = b.progress;
        if (IsShop(b.type)) fill = (float)b.PartsTotal() / SHOP_PART_CAP;  // finished parts waiting
        if (b.type == B_DEPOT) fill = (float)g.GParts((int)bi, -1) / std::max<int64_t>(1, g.GPartCap((int)bi));
        if ((b.type == B_LAUNCHER || b.type == B_CONVERTER || IsShop(b.type) || b.type == B_ASSEMBLY) && b.staffed && !b.why.empty()) {
            std::string st = b.why;
            if (IsShop(b.type)) st = st.rfind("Full", 0) == 0 ? "full: needs a transport" : st.rfind("Waiting for materials", 0) == 0 ? "waiting for materials" : st;
            if (b.type == B_ASSEMBLY) st = st.rfind("Idle", 0) == 0 ? "idle" : st.find("waiting for") != std::string::npos ? "waiting for materials or parts" : st;
            Txt(st.c_str(), (int)(p.x - Measure(st.c_str(), 12) / 2), (int)(p.y + fs + 12), 12, b.type == B_ASSEMBLY && st == "idle" ? UI_DIM : Rgb(250, 140, 110));
        } else if (IsShop(b.type) && b.staffed && b.job >= 0) {
            const char* st = TextFormat("making %s", PART_SHORT[b.job]);
            Txt(st, (int)(p.x - Measure(st, 12) / 2), (int)(p.y + fs + 12), 12, Rgb(130, 220, 130));
        } else if (b.type == B_ASSEMBLY && b.staffed && b.job >= 0) {
            const char* st = TextFormat("building a %s", UNIT_NAME[b.job % 16]);
            Txt(st, (int)(p.x - Measure(st, 12) / 2), (int)(p.y + fs + 12), 12, Rgb(130, 220, 130));
        }
        if (IsWaterSource(b.type) && b.staffed) {  // no gauge: show running / stopped
            const char* st = b.target < 0 ? "no pipeline to tanks" : b.tankFull ? "tanks full" : MeltsIce(b.type) ? "melting ice" : "pumping";
            Txt(st, (int)(p.x - Measure(st, 12) / 2), (int)(p.y + fs + 6), 12, b.target >= 0 && !b.tankFull ? Rgb(130, 220, 130) : Rgb(250, 140, 110));
            continue;
        }
        DrawRectangleRounded(Rectangle{p.x - tw / 2, p.y + fs + 6, tw, 4}, 1, 4, Rgb(30, 30, 36));
        DrawRectangleRounded(Rectangle{p.x - tw / 2, p.y + fs + 6, tw * std::min(1.0f, fill), 4}, 1, 4, fill >= 0.93f ? Rgb(240, 90, 70) : Rgb(120, 210, 130));
    }
    for (const Site& st : g.sites) {  // building sites and upgrades: progress
        if ((st.kind != SITE_BUILDING && st.kind != SITE_UPGRADE) || R * z < 7 || !a.showLabels) continue;
        std::vector<int> fp;
        if (!g.Footprint(st.type, st.x, st.y, fp, st.rot)) continue;
        int cx, cy;
        if (BSPEC[st.type].nAx > 0) { cx = fp[0] % a.map.W; cy = fp[0] / a.map.W; }
        else { cx = st.x + BSPEC[st.type].w / 2; cy = st.y + BSPEC[st.type].h / 2; }
        float lift = st.kind == SITE_UPGRADE ? R * 4.6f : R * 2.4f;
        Vector2 p = GetWorldToScreen2D(Proj(PlanX(cx, cy), PlanY(cy), TileH(a, cx, cy) + lift), a.cam);
        const char* label = st.kind == SITE_UPGRADE ? TextFormat("upgrading to L%d: %d%%", st.level, (int)(st.Done() * 100))
                          : st.active ? TextFormat("%s: building %d%%", BuildingLabel(st.type), (int)(st.Done() * 100))
                                      : TextFormat("%s: waiting for a crew", BuildingLabel(st.type));
        float tw = Measure(label, 13);
        DrawRectangleRounded(Rectangle{p.x - tw / 2 - 6, p.y - 2, tw + 12, 18}, 0.5f, 6, Rgb(10, 12, 18, 170));
        Txt(label, (int)(p.x - tw / 2), (int)p.y, 13, st.active ? Rgb(240, 190, 90) : UI_DIM);
    }
    for (size_t i = 0; i < g.units.size(); i++) {
        const Unit& u = g.units[i];
        if (!u.alive) continue;
        bool warn = u.state == S_WAITING || (!u.note.empty() && u.note.rfind("Done", 0) != 0 && (u.state == S_UNLOADING || u.state == S_LOADING || u.state == S_IDLE));
        if (!warn) continue;
        float h;
        Vector2 pp = UnitPlan(a, u, &h);
        Vector2 p = GetWorldToScreen2D(Proj(pp.x, pp.y, h + R * 1.6f), a.cam);
        DrawCircleV(p, 9, Rgb(255, 120, 70));
        Txt("!", (int)p.x - 2, (int)p.y - 9, 16, Rgb(30, 20, 10));
    }
}

// ------------------------------------------------------- terrain brush
static void BrushTiles(const Map& m, int cx, int cy, int r, std::vector<int>& out) {
    out.clear();
    for (int y = std::max(0, cy - r); y <= std::min(m.H - 1, cy + r); y++)
        for (int x = std::max(0, cx - r - 1); x <= std::min(m.W - 1, cx + r + 1); x++)
            if (HexDist(cx, cy, x, y) <= r) out.push_back(y * m.W + x);
}
static void DrawBrush(App& a) {
    if (a.playing || a.terrTool == TT_INSPECT || a.mode != VIEW_SURFACE || a.hovX < 0) return;
    PrepareHex();
    std::vector<int> t;
    BrushTiles(a.map, a.hovX, a.hovY, a.brush, t);
    static const Color C[TT_COUNT] = {{255, 255, 255, 255}, {120, 240, 140, 255}, {250, 130, 100, 255}, {120, 200, 255, 255}, {230, 200, 120, 255}};
    for (int k : t) HexOutlineAt(TileTop(a, k % a.map.W, k / a.map.W), C[a.terrTool], std::max(1.5f / a.cam.zoom, 1.0f));
}

// ------------------------------------------------------- menu pictures
// A tiny map with one building or unit, drawn by the normal map/object code
// into a texture. Heights come from `hf`; `water` turns the top tiles to water.
template <class HF>
static void MiniScene(App& s, int body, int W, int H, HF hf, bool water) {
    Map& m = s.map;
    m = Map();
    m.body = body; m.W = W; m.H = H; m.D = 9; m.minH = 2; m.maxH = 9;
    m.vox.assign((size_t)W * H * m.D, Voxel());
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int h = std::clamp(hf(x, y), 1, m.D);
            for (int z = 0; z < h; z++) {
                Voxel& v = m.At(x, y, z);
                v.mat = z == 0 ? M_BEDROCK : M_GROUND;
                const uint16_t pm[E_COUNT] = {300, 80, 30, 240, 80, 90, 140, 20, 20};
                for (int e = 0; e < E_COUNT; e++) v.pm[e] = pm[e];
                v.units = (uint16_t)RandomOreUnits(x, y, z, 7);
            }
            if (water) m.At(x, y, h - 1).mat = M_WATER;
        }
    m.RecomputeAllTops();
    s.game.Init(&m);
    for (int e = 0; e < E_COUNT; e++) s.game.supplies[e] = 1000000;
    s.mode = VIEW_SURFACE;
    s.playing = true;
    s.grid = true;
    s.angle = 0;
    s.cacheDirty = true;
    s.order.clear();
}
static void RenderIcon(App& s, RenderTexture2D& tex) {
    SetView(s);
    const float PX = (float)tex.texture.width;
    const Map& m = s.map;
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    bool tall = false;
    for (const Building& b : s.game.buildings) tall |= b.alive;
    for (int y = 0; y < m.H; y++)
        for (int x = 0; x < m.W; x++) {
            float top = ElevPx(s, m.Top(x, y));
            for (float h : {-(float)m.minH * ESTEP, top, top + (tall ? R * 2.4f : R * 1.2f)}) {
                Vector2 p = Proj(PlanX(x, y), PlanY(y), h);
                minx = std::min(minx, p.x - R); maxx = std::max(maxx, p.x + R);
                miny = std::min(miny, p.y - R * ISO); maxy = std::max(maxy, p.y + R * ISO);
            }
        }
    s.cam.zoom = std::min(PX / (maxx - minx), PX / (maxy - miny)) * 0.96f;
    s.cam.offset = Vector2{PX / 2.0f, PX / 2.0f};
    s.cam.target = Vector2{(minx + maxx) / 2, (miny + maxy) / 2};
    s.cam.rotation = 0;
    Rectangle view = {0, 0, PX, PX};
    BeginTextureMode(tex);
    ClearBackground(Rgb(17, 19, 26));
    BeginMode2D(s.cam);
    DrawMap(s, view);
    DrawObjects(s, view);
    EndMode2D();
    EndTextureMode();
}
// A small scene with one building or vehicle at a level: for the build menu icons (level 1)
// and the pictures of each level in the technology tree
struct IconBld { int type, icon, w, h; bool water; };
static const IconBld ICON_BLD[] = {{B_PROCESSOR, IC_PROCESSOR, 3, 3, false}, {B_WAREHOUSE, IC_WAREHOUSE, 5, 3, false},
                     {B_PUMP, IC_PUMP, 3, 3, true}, {B_TANK, IC_TANK, 3, 3, false},
                     {B_GREENHOUSE, IC_GREENHOUSE, 4, 2, false}, {B_FOODSTORE, IC_FOODSTORE, 3, 2, false},
                     {B_QUARTERS, IC_QUARTERS, 3, 3, false}, {B_UNIVERSITY, IC_UNIVERSITY, 3, 3, false},
                     {B_BOILER, IC_BOILER, 3, 3, false},
                     {B_SOLAR, IC_SOLAR, 3, 3, false}, {B_BATTERY, IC_BATTERY, 3, 3, false}, {B_COMBUSTION, IC_COMBUSTION, 3, 3, false},
                     {B_WIND, IC_WIND, 3, 3, false}, {B_FISSION, IC_FISSION, 3, 3, false}, {B_FUSION, IC_FUSION, 3, 3, false},
                     {B_LAUNCHER, IC_LAUNCHER, 3, 3, false}, {B_CONVERTER, IC_CONVERTER, 3, 3, false},
                     {B_DEPOT, IC_DEPOT, 4, 2, false}, {B_FABSHOP, IC_FABSHOP, 3, 3, false}, {B_MECHSHOP, IC_MECHSHOP, 3, 3, false},
                     {B_ELECSHOP, IC_ELECSHOP, 3, 2, false}, {B_ASSEMBLY, IC_ASSEMBLY, 4, 3, false},
                     {B_INTAKE, IC_INTAKE, 3, 3, true}, {B_ICEDRILL, IC_ICEDRILL, 3, 3, false}};
static void StageBuilding(App& s, int body, const IconBld& b, int level) {
    auto flat = [](int, int) { return 2; };
    MiniScene(s, body, b.w, b.h, flat, b.water);
    if (MeltsIce(b.type))  // on an ice sheet
        for (int y = 0; y < b.h; y++) for (int x = 0; x < b.w; x++) s.map.At(x, y, s.map.Top(x, y) - 1).mat = M_ICE;
    int ax, ay;
    if (b.type == B_PUMP || b.type == B_BOILER) { ax = 0; ay = 0; }
    else if (IsSmallSource(b.type)) { ax = 1; ay = 1; }
    else if (b.type == B_TANK) { ax = 1; ay = 0; }
    else if (b.type == B_QUARTERS) { ax = 1; ay = 1; }
    else Game::AnchorFor(b.type, b.w / 2, b.h / 2, ax, ay);
    int id = s.game.AddBuilding(b.type, ax, ay, 0, level);  // no checks: the picture shows every kind
    if (IsPlant(b.type)) s.game.buildings[id].output = 1;   // running
    if (b.type == B_BATTERY) s.game.buildings[id].charge = BATTERY_CAP * 0.7f;
    if (b.type == B_LAUNCHER) s.game.buildings[id].progress = 0.8f;
    if (b.type == B_SOLAR) s.game.time = DAY_LENGTH / 4;  // noon
    if (id >= 0 && b.type == B_TANK) s.game.buildings[id].water = TANK_CAP / 2;
    if (id >= 0 && b.type == B_FOODSTORE) s.game.buildings[id].food = FOOD_CAP / 2;
    if (id >= 0 && b.type == B_QUARTERS) s.game.buildings[id].residents = 10;
    if (id >= 0 && b.type == B_UNIVERSITY) s.game.buildings[id].target = 0;  // lit windows
    if (id >= 0 && (MeltsIce(b.type) || b.type == B_INTAKE)) s.game.buildings[id].target = 0;  // steam, a running pump
    if (id >= 0 && IsShop(b.type)) s.game.buildings[id].job = ShopPart(b.type, 0);  // working
    if (id >= 0 && b.type == B_ASSEMBLY) { s.game.buildings[id].job = U_TRANSPORT + 16; s.game.buildings[id].progress = 0.8f; }
    if (id >= 0 && b.type == B_DEPOT) s.game.buildings[id].parts[0] = DEPOT_CAP * 2 / 3;
    if (id >= 0 && b.type == B_GREENHOUSE) {  // show it growing
        Building& g = s.game.buildings[id];
        g.water = GH_WATER_CAP; g.mat[E_BASIC_ORG] = GH_BASIC_CAP; g.mat[E_COMPLEX_ORG] = GH_COMPLEX_CAP; g.mat[E_NITRATE] = GH_NITRATE_CAP; g.progress = 0.8f;
    }

}
static void StageUnit(App& s, int body, int type, int level) {
    auto flat = [](int, int) { return 2; };
    MiniScene(s, body, 3, 3, flat, false);
    if (type == U_TRANSPORT) for (int x = 0; x < 3; x++) s.game.PlaceRoad(x, 1);
    s.game.SpawnUnit(type, 1, 1, level);
    if (type == U_TRANSPORT) s.game.units[0].mat[0] = TRANSPORT_CAP * 2 / 3;
    if (type == U_GRADER) s.game.units[0].fill = GRADER_FILL_CAP / 2;
    s.facing.assign(1, type == U_TRANSPORT ? 0.0f : 0.5f);
}
// The pictures of every level for the technology tree, a few per frame (they are built when the
// window is first opened, so the start of the game is not slowed down)
static int RowTech(int r, int& kind) { int t2 = TechIndex(r, 2); kind = TECH[t2].kind; return TECH[t2].type; }
static void BuildLevelIcons(App& a, int budget) {
    const int N = TECH_ROWS * (MAX_LEVEL - 1);
    if (a.levelIconBody != a.map.body) { a.levelIconsDone = 0; a.levelIconBody = a.map.body; }
    if (a.levelIconsDone >= N) return;
    App* sp = new App();
    App& s = *sp;
    for (; a.levelIconsDone < N && budget > 0; a.levelIconsDone++, budget--) {
        int r = a.levelIconsDone / (MAX_LEVEL - 1), l = a.levelIconsDone % (MAX_LEVEL - 1) + 2, kind;
        int type = RowTech(r, kind);
        RenderTexture2D& rt = a.levelIcons[r][l];
        if (rt.id == 0) { rt = LoadRenderTexture(120, 120); SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR); }
        if (kind == TK_UNIT) StageUnit(s, a.map.body, type, l);
        else for (const IconBld& b : ICON_BLD) if (b.type == type) { StageBuilding(s, a.map.body, b, l); break; }
        RenderIcon(s, rt);
    }
    delete sp;
}
static void BuildIcons(App& a) {
    if (a.iconsReady && a.iconBody == a.map.body) return;
    for (int i = 0; i < IC_COUNT; i++) {
        if (a.icons[i].id == 0) {
            a.icons[i] = LoadRenderTexture(ICON_PX, ICON_PX);
            SetTextureFilter(a.icons[i].texture, TEXTURE_FILTER_BILINEAR);
        }
    }
    int body = a.map.body;
    App* sp = new App();  // big struct: keep it off the stack
    App& s = *sp;
    auto flat = [](int, int) { return 2; };
    // road and pipe: a junction across a small patch
    const int net[][2] = {{0, 1}, {1, 1}, {2, 1}, {1, 0}, {1, 2}};
    MiniScene(s, body, 3, 3, flat, false);
    for (auto& t : net) s.game.PlaceRoad(t[0], t[1]);
    RenderIcon(s, a.icons[IC_ROAD]);
    MiniScene(s, body, 3, 3, flat, false);
    for (auto& t : net) s.game.PlacePipe(t[0], t[1]);
    RenderIcon(s, a.icons[IC_PIPE]);
    // buildings, centred
    for (const IconBld& b : ICON_BLD) { StageBuilding(s, body, b, 1); RenderIcon(s, a.icons[b.icon]); }
    // units
    for (int t = 0; t < U_TYPE_COUNT; t++) { StageUnit(s, body, t, 1); RenderIcon(s, a.icons[t == U_HARVESTER ? IC_HARVESTER : t == U_TRANSPORT ? IC_TRANSPORT : IC_GRADER]); }
    // terrain tools
    s.playing = false;
    auto terr = [&](int icon, auto hf) {
        MiniScene(s, body, 5, 5, hf, false);
        s.playing = false;
        s.heightCol = true;
        s.map.minH = 1; s.map.maxH = 8;
        RenderIcon(s, a.icons[icon]);
    };
    terr(IC_RAISE, [](int x, int y) { int d = HexDist(2, 2, x, y); return d == 0 ? 7 : d == 1 ? 5 : 3; });
    terr(IC_LOWER, [](int x, int y) { int d = HexDist(2, 2, x, y); return d == 0 ? 2 : d == 1 ? 4 : 6; });
    terr(IC_FLATTEN, [](int x, int y) { int d = HexDist(2, 2, x, y); return d <= 1 ? 4 : 2 + (x * 7 + y * 3) % 5; });
    terr(IC_SMOOTH, [](int x, int y) { return 2 + (x + y) / 2; });
    s.heightCol = false;
    delete sp;
    a.iconsReady = true;
    a.iconBody = body;
}
static void DrawIcon(const App& a, int icon, Rectangle r) {
    if (!a.iconsReady || icon < 0) return;
    const Texture2D& t = a.icons[icon].texture;
    DrawTexturePro(t, Rectangle{0, 0, (float)t.width, -(float)t.height}, r, Vector2{0, 0}, 0, WHITE);
}

// ---------------------------------------------------------------------- UI
// A window on top (research): controls drawn under it ignore the mouse
static Rectangle gModal = {0, 0, 0, 0};
static bool gInModal = false;
static Rectangle TechRect();
static Rectangle gClip;
static bool Covered(Vector2 mp) {
    if (gClip.width > 0 && !CheckCollisionPointRec(mp, gClip)) return true;  // scrolled out of the panel
    return !gInModal && gModal.width > 0 && CheckCollisionPointRec(mp, gModal);
}
static bool Button(Rectangle r, const char* label, bool on = false, bool enabled = true, int fs = 18) {
    Vector2 mp = GetMousePosition();
    bool hot = enabled && CheckCollisionPointRec(mp, r) && !Covered(mp);
    Color bg = !enabled ? Rgb(36, 39, 50) : on ? Rgb(52, 108, 170) : hot ? Rgb(66, 74, 96) : Rgb(46, 51, 66);
    float round = std::min(0.6f, 14.0f / std::max(1.0f, std::min(r.width, r.height)));
    DrawRectangleRounded(r, round, 8, bg);
    DrawRectangleRoundedLinesEx(r, round, 8, 1, on ? Rgb(110, 170, 235) : hot ? Rgb(110, 120, 150) : UI_LINE);
    int tw = Measure(label, fs);
    Txt(label, (int)(r.x + (r.width - tw) / 2), (int)(r.y + (r.height - fs) / 2), fs, enabled ? UI_TEXT : Rgb(95, 98, 110));
    return hot && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static std::string Units(double v) {
    char b[32];
    if (v >= 1e9) snprintf(b, sizeof b, "%.2fG", v / 1e9);
    else if (v >= 1e6) snprintf(b, sizeof b, "%.2fM", v / 1e6);
    else if (v >= 1e4) snprintf(b, sizeof b, "%.1fk", v / 1e3);
    else snprintf(b, sizeof b, "%.0f", v);
    return b;
}

static std::string Fit(const std::string& s, int maxW, int fs) {
    if (Measure(s.c_str(), fs) <= maxW) return s;
    std::string t = s;
    while (!t.empty() && Measure((t + "...").c_str(), fs) > maxW) t.pop_back();
    return t + "...";
}

static void ClampSize(App& a) {
    const BodySpec& b = BODY[a.gp.body];
    a.gp.w = std::clamp(a.gp.w, b.minSize, b.maxSize);
    a.gp.h = std::clamp(a.gp.h, b.minSize, b.maxSize);
    if (a.square) a.gp.h = a.gp.w;
}

static void DrawMenu(App& a) {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    ClearBackground(UI_BG);
    TitleTxt("COLONY PLANNER", 40, 24, 38, UI_ACCENT);
    Txt("Map generator prototype", 42, 66, 18, UI_DIM);

    // ---- new map
    int x = 40, y = 110;
    DrawRectangleRounded(Rectangle{(float)(x - 16), (float)(y - 14), 470, 476}, 0.06f, 8, UI_PANEL);
    Txt("New map", x, y, 22, UI_TEXT); y += 38;
    Txt("Body", x, y + 6, 18, UI_DIM);
    for (int b = 0; b < BODY_COUNT; b++)
        if (Button(Rectangle{(float)(x + 90 + b * 120), (float)y, 112, 30}, BODY[b].name, a.gp.body == b)) {
            a.gp.body = b;
            a.gp.w = a.gp.h = (BODY[b].minSize + BODY[b].maxSize) / 2;
        }
    y += 40;
    const BodySpec& bs = BODY[a.gp.body];
    char buf[160];
    if (bs.seaMax > 0) snprintf(buf, sizeof buf, "Size %d-%d, heights %d-%d, water level %d-%d", bs.minSize, bs.maxSize, bs.minH, bs.maxH, bs.seaMin, bs.seaMax);
    else snprintf(buf, sizeof buf, "Size %d-%d, heights %d-%d", bs.minSize, bs.maxSize, bs.minH, bs.maxH);
    Txt(buf, x + 90, y, 16, UI_DIM); y += 26;
    int step = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) ? 10 : 1;
    auto sizeRow = [&](const char* label, int& v) {
        Txt(label, x, y + 6, 18, UI_DIM);
        if (Button(Rectangle{(float)(x + 90), (float)y, 36, 30}, "-")) v -= step;
        snprintf(buf, sizeof buf, "%d", v);
        Txt(buf, x + 140, y + 6, 20, UI_TEXT);
        if (Button(Rectangle{(float)(x + 190), (float)y, 36, 30}, "+")) v += step;
        y += 38;
    };
    sizeRow("Width", a.gp.w);
    ClampSize(a);
    if (a.square) {
        Txt("Height", x, y + 6, 18, UI_DIM);
        snprintf(buf, sizeof buf, "%d (square)", a.gp.h);
        Txt(buf, x + 140, y + 6, 20, UI_TEXT);
        y += 38;
    } else sizeRow("Height", a.gp.h);
    if (Button(Rectangle{(float)(x + 310), (float)(y - 76), 100, 30}, "Square", a.square)) { a.square = !a.square; ClampSize(a); }
    if (Button(Rectangle{(float)(x + 310), (float)(y - 38), 100, 30}, "Random")) {
        a.gp.w = GetRandomValue(bs.minSize, bs.maxSize);
        a.gp.h = a.square ? a.gp.w : GetRandomValue(bs.minSize, bs.maxSize);
    }
    ClampSize(a);
    Txt("(Shift + click: steps of 10)", x + 90, y, 14, UI_DIM); y += 24;

    Txt("Water", x, y + 6, 18, UI_DIM);
    if (a.gp.body == BODY_ASTEROID) {
        Txt("Ice pockets only", x + 90, y + 6, 18, UI_TEXT);
    } else {
        const char* wl[3] = {"Random", "Yes", "No"};
        for (int i = 0; i < 3; i++)
            if (Button(Rectangle{(float)(x + 90 + i * 100), (float)y, 92, 30}, wl[i], a.gp.water == i)) a.gp.water = i;
    }
    y += 42;

    Txt("Seed", x, y + 6, 18, UI_DIM);
    Rectangle sr = {(float)(x + 90), (float)y, 150, 30};
    DrawRectangleRec(sr, a.seedFocus ? Rgb(20, 22, 28) : Rgb(40, 43, 55));
    DrawRectangleLinesEx(sr, 1, a.seedFocus ? UI_ACCENT : UI_LINE);
    std::string shown = a.seedText + (a.seedFocus && fmod(GetTime(), 1.0) < 0.5 ? "_" : "");
    Txt(shown.c_str(), (int)sr.x + 8, (int)sr.y + 6, 20, UI_TEXT);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) a.seedFocus = CheckCollisionPointRec(GetMousePosition(), sr);
    if (a.seedFocus && a.nameFocus) a.nameFocus = false;
    if (a.seedFocus) {
        int ch;
        while ((ch = GetCharPressed()) != 0)
            if (ch >= '0' && ch <= '9' && a.seedText.size() < 9) a.seedText += (char)ch;
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !a.seedText.empty()) a.seedText.pop_back();
    }
    if (Button(Rectangle{(float)(x + 250), (float)y, 100, 30}, "New seed")) a.seedText = std::to_string(RandomSeed());
    y += 42;

    // map name: empty = automatic (body, size and seed)
    Txt("Name", x, y + 6, 18, UI_DIM);
    Rectangle nr = {(float)(x + 90), (float)y, 340, 30};
    DrawRectangleRec(nr, a.nameFocus ? Rgb(20, 22, 28) : Rgb(40, 43, 55));
    DrawRectangleLinesEx(nr, 1, a.nameFocus ? UI_ACCENT : UI_LINE);
    if (a.nameText.empty() && !a.nameFocus) {
        GenParams gp2 = a.gp;
        gp2.seed = a.seedText.empty() ? 0 : (uint32_t)std::stoul(a.seedText);
        Txt(Fit(DefaultMapName(gp2) + "  (automatic)", 324, 18).c_str(), (int)nr.x + 8, (int)nr.y + 6, 18, UI_DIM);
    } else {
        std::string nshown = a.nameText + (a.nameFocus && fmod(GetTime(), 1.0) < 0.5 ? "_" : "");
        Txt(Fit(nshown, 324, 18).c_str(), (int)nr.x + 8, (int)nr.y + 6, 18, UI_TEXT);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) a.nameFocus = CheckCollisionPointRec(GetMousePosition(), nr);
    if (a.nameFocus) {
        int ch;
        while ((ch = GetCharPressed()) != 0)  // letters, digits, space and a few safe signs (it is also the file name)
            if (a.nameText.size() < 40 && ch < 128 && (isalnum(ch) || strchr(" -_().,'", ch))) a.nameText += (char)ch;
        if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !a.nameText.empty()) a.nameText.pop_back();
    }
    y += 50;

    if (Button(Rectangle{(float)x, (float)y, 200, 44}, "Generate map", false, true, 22) ||
        (IsKeyPressed(KEY_ENTER) && a.genState == 0)) {
        if (a.seedText.empty()) a.seedText = std::to_string(RandomSeed());
        a.gp.seed = (uint32_t)std::stoul(a.seedText);
        a.genState = 1;
    }
    Txt("Saved to the maps folder.", x + 214, y + 14, 16, UI_DIM);

    // ---- files
    int fx = 540, fy = 110, fw = std::max(300, sw - fx - 40);
    auto list = [&](const char* title, const char* hint, std::vector<FileEntry>& files, bool saves) {
        Txt(title, fx, fy, 22, UI_TEXT);
        Txt(hint, fx + Measure(title, 22) + 14, fy + 6, 15, UI_DIM);
        fy += 32;
        if (files.empty()) { Txt("(none yet)", fx, fy, 18, UI_DIM); fy += 30; }
        int shownCount = 0, maxRows = std::max(3, (sh - 200) / 2 / 32);
        for (auto& f : files) {
            if (shownCount++ >= maxRows) { Txt("... more in the folder", fx, fy, 16, UI_DIM); fy += 26; break; }
            if (Button(Rectangle{(float)fx, (float)fy, (float)fw, 28}, "", false, true)) LoadFile(a, f.path, saves);
            Txt(Fit(f.label, fw - 20, 18).c_str(), fx + 10, fy + 5, 18, UI_TEXT);
            fy += 32;
        }
        fy += 18;
    };
    list("Maps", "shareable files; reshape the terrain before playing", a.maps, false);
    if (a.screen != SCR_MENU) return;  // a click above opened a file
    list("Saved games", "copies of a map being played", a.saves, true);
    if (a.screen != SCR_MENU) return;

    snprintf(buf, sizeof buf, "Folder: %s", a.baseDir.string().c_str());
    Txt(Fit(buf, sw - 80, 15).c_str(), 40, sh - 52, 15, UI_DIM);
    if (GetTime() < a.statusUntil) Txt(a.status.c_str(), 40, sh - 28, 18, UI_ACCENT);
}

static int Section(const char* title, int x, int y, int iw) {
    y += 4;
    Txt(title, x, y, 13, UI_ACCENT);
    int tw = Measure(title, 13);
    DrawLine(x + tw + 8, y + 9, x + iw, y + 9, UI_LINE);
    return y + 22;
}
// label on the left (dim), value on the right
static int Row(const char* label, const char* value, int x, int y, int iw, Color vc = UI_TEXT, int fs = 15) {
    Txt(label, x, y, fs, UI_DIM);
    Txt(value, x + iw - Measure(value, fs), y, fs, vc);
    return y + fs + 4;
}
static int SwatchRow(Color sw, const char* label, const char* value, int x, int y, int iw, const char* sub = nullptr) {
    DrawRectangleRounded(Rectangle{(float)x, (float)y + 4, 10, 10}, 0.3f, 4, sw);
    Txt(label, x + 16, y, 15, UI_TEXT);
    int vx = x + iw - Measure(value, 15);
    Txt(value, vx, y, 15, UI_TEXT);
    if (sub) Txt(sub, vx - 10 - Measure(sub, 12), y + 3, 12, UI_DIM);
    return y + 19;
}
static void DrawBar(int x, int y, int w, float t, Color c) {
    DrawRectangleRounded(Rectangle{(float)x, (float)y, (float)w, 9}, 1, 6, Rgb(16, 18, 24));
    float fw = w * std::clamp(t, 0.0f, 1.0f);
    if (fw > 2) DrawRectangleRounded(Rectangle{(float)x, (float)y, fw, 9}, 1, 6, c);
}

static std::string Num(int64_t v) {  // 12345 -> "12,345"
    std::string s = std::to_string(v), out;
    int n = 0;
    for (int i = (int)s.size() - 1; i >= 0; i--) { out.insert(out.begin(), s[i]); if (++n % 3 == 0 && i > 0 && s[i - 1] != '-') out.insert(out.begin(), ','); }
    return out;
}

static int DrawMaterials(int x, int y, int iw, const int64_t* mat, int64_t cap, App* trashFor = nullptr, int bld = -1, int want = -2) {
    int64_t total = 0;
    for (int e = 0; e < E_COUNT; e++) total += mat[e];
    Txt(TextFormat("Materials %s / %s", Num(total).c_str(), Num(cap).c_str()), x, y, 15, UI_TEXT); y += 18;
    DrawBar(x, y, iw, cap > 0 ? (float)total / cap : 0, total >= cap ? Rgb(230, 90, 70) : Rgb(120, 200, 120)); y += 16;
    for (int e = 0; e < E_COUNT; e++) {
        Txt(COMP_NAME[e], x, y, 14, COMP_COL[e]);
        if (want == e) Txt("wanted", x + Measure(COMP_NAME[e], 14) + 8, y + 1, 12, UI_ACCENT);
        std::string v = Num(mat[e]);
        int right = trashFor ? x + iw - 58 : x + iw;
        Txt(v.c_str(), right - Measure(v.c_str(), 14), y, 14, UI_TEXT);
        if (trashFor && Button(Rectangle{(float)(x + iw - 52), (float)(y - 2), 52, 18}, "Trash", false, mat[e] > 0, 12))
            trashFor->game.Trash(bld, e, mat[e]), trashFor->unsaved = true;
        y += 20;
    }
    return y;
}

static int WrapTxt(const char* text, int x, int y, int w, int fs, Color c);
static std::string CostText(const Cost& c) {
    std::string t;
    for (int e = 0; e < E_COUNT; e++)
        if (c.m[e]) t += (t.empty() ? "" : ", ") + Num(c.m[e]) + " " + SHORT_NAME[e];
    std::string p;
    for (int k = 0; k < P_COUNT; k++)
        if (c.p[k]) p += (p.empty() ? "" : ", ") + Num(c.p[k]) + " " + PART_SHORT[k];
    if (!p.empty()) t += (t.empty() ? "parts: " : "; parts: ") + p;
    return t;
}
static int64_t PartsIn(const Cost& c) { int64_t n = 0; for (int k = 0; k < P_COUNT; k++) n += c.p[k]; return n; }
static bool PartsOk(const Game& g, const Cost& c) { for (int k = 0; k < P_COUNT; k++) if (g.PartStock(k) < c.p[k]) return false; return true; }
// Level, and the upgrade button when research allows the next level
static int DrawUpgrade(App& a, int kind, int id, int type, int level, int x, int y, int iw) {
    Game& g = a.game;
    if (kind == TK_BUILDING && TechRow(kind, type) < 0) {
        Txt("One level only: build a better kind instead", x, y, 13, UI_DIM);
        return y + 20;
    }
    Txt(TextFormat("Level %d of %d", level, MAX_LEVEL), x, y, 16, UI_TEXT);
    for (int k = 0; k < MAX_LEVEL; k++) DrawCircle(x + 118 + k * 12, y + 9, 4, k < level ? UI_ACCENT : Rgb(60, 64, 80));
    y += 22;
    if (kind == TK_BUILDING && g.buildings[id].upgrading) {
        int si = g.UpgradeSite(id);
        if (si >= 0) {
            const Site& st = g.sites[si];
            Txt(st.active ? TextFormat("Upgrading to level %d: %d%%, %d s left", st.level, (int)(st.Done() * 100), (int)std::ceil(st.left))
                          : TextFormat("Upgrade to level %d is waiting for a crew", st.level), x, y, 14, Rgb(240, 190, 90));
            y += 17;
            DrawBar(x, y, iw, st.Done(), Rgb(240, 180, 60)); y += 12;
            Txt("It keeps working at its level until then.", x, y, 12, UI_DIM); y += 18;
            return y;
        }
    }
    if (level >= MAX_LEVEL) { Txt("Top level", x, y, 13, UI_DIM); return y + 20; }
    int t = g.TechFor(kind, type, level + 1);
    if (g.MaxLevel(kind, type) <= level) {
        Txt(TextFormat("Level %d needs research: %s", level + 1, t >= 0 ? TECH[t].name : "?"), x, y, 13, UI_DIM); y += 17;
        if (t >= 0) y = WrapTxt(TextFormat("(%s)", TECH[t].effect), x, y, iw, 12, UI_DIM);
        return y + 4;
    }
    Cost c = g.UpgradeCost(kind, type, level + 1);
    std::string why = g.CanUpgrade(kind, id);
    y = WrapTxt(TextFormat("Level %d: %s", level + 1, TECH[t].effect), x, y, iw, 13, Rgb(150, 200, 255));
    y = WrapTxt(("Cost: " + CostText(c)).c_str(), x, y, iw, 12, why.empty() ? Rgb(170, 220, 170) : Rgb(250, 130, 110));
    float bw = (iw - 6) / 2.0f;
    if (Button(Rectangle{(float)x, (float)y + 2, bw, 26}, TextFormat("Upgrade to level %d", level + 1), false, why.empty(), 13)) {
        g.Upgrade(kind, id); a.unsaved = true;
    }
    if (Button(Rectangle{x + bw + 6, (float)y + 2, bw, 26}, "Upgrade all of this kind", false, why.empty(), 12)) {
        int n = g.UpgradeAll(kind, type);
        SetStatus(a, TextFormat("Upgraded %d (as far as research and materials allow)", n));
        a.unsaved = true;
    }
    return y + 34;
}
static int DrawBuildingPanel(App& a, int x, int y, int iw) {
    Building& b = a.game.buildings[a.selBld];
    int num = 0, prefers = 0;
    for (int k = 0; k <= a.selBld; k++) if (a.game.buildings[k].alive && a.game.buildings[k].type == b.type) num++;
    for (const Unit& u : a.game.units) if (u.alive && u.pref == a.selBld) prefers++;
    static const char* TITLE[B_TYPE_COUNT] = {"Ore processor (foundry)", "Warehouse", "Water pump", "Water tank facility", "Greenhouse", "Food storage", "Living quarters", "University", "Ice boiler",
                                              "Solar array", "Battery bank", "Combustion plant", "Wind turbine", "Fission reactor", "Fusion reactor",
                                              "Space launcher", "Material converter",
                                              "Parts depot", "Fabrication shop", "Mechanical shop", "Electronics shop", "Assembly plant",
                                              "Water intake", "Ice drill"};
    Txt(TextFormat("%s #%d", TITLE[b.type], num), x, y, 20, UI_ACCENT); y += 24;
    if (b.type == B_PROCESSOR) { Txt(TextFormat("Preferred by %d harvester%s", prefers, prefers == 1 ? "" : "s"), x, y, 14, UI_DIM); y += 18; }
    std::vector<int> fp;
    a.game.Footprint(b.type, b.x, b.y, fp, b.rot);
    y = DrawUpgrade(a, TK_BUILDING, a.selBld, b.type, b.level, x, y, iw);
    const Color WARN = Rgb(250, 120, 100), OFF = Rgb(240, 180, 90);
    if (BSPEC[b.type].staff == 0) Txt("No workers needed", x, y, 14, UI_DIM);
    else if (!b.staffOn && b.crew) Txt(TextFormat("Staffing off: %d workers leave after the current task", BSPEC[b.type].staff), x, y, 14, OFF);
    else if (!b.staffOn) Txt(TextFormat("Staffing off: no workers (%d people freed)", BSPEC[b.type].staff), x, y, 14, OFF);
    else if (b.crew) Txt(TextFormat("Workers: %d people", BSPEC[b.type].staff), x, y, 14, UI_DIM);
    else Txt(TextFormat("No workers: needs %d people (everyone is busy)", BSPEC[b.type].staff), x, y, 14, WARN);
    y += 18;
    bool usesPower = b.PowerUse() > 0 && !IsPlant(b.type) && b.type != B_BATTERY;
    if (b.PowerUse() > 0) {
        if (!b.powerOn && usesPower) Txt(TextFormat("Power: off the grid (saves %.0f kW)", b.PowerUse()), x, y, 14, OFF);
        else if (b.powered) Txt(TextFormat("Power: uses %.0f kW", b.PowerUse()), x, y, 14, UI_DIM);
        else Txt(TextFormat("No power: needs %.0f kW (build power plants)", b.PowerUse()), x, y, 14, WARN);
        y += 18;
    }
    {  // player switches: production (machine shops), power, staffing
        std::vector<int> sw;  // 0 production, 1 power, 2 staffing
        if (IsShop(b.type)) sw.push_back(0);
        if (usesPower || IsPlant(b.type)) sw.push_back(1);
        if (BSPEC[b.type].staff > 0) sw.push_back(2);
        if (!sw.empty()) {
            float bw = (iw - 4.0f * (sw.size() - 1)) / sw.size();
            for (size_t k = 0; k < sw.size(); k++) {
                Rectangle rb = {x + k * (bw + 4), (float)y, bw, 24};
                bool* flag = sw[k] == 0 ? &b.prodOn : sw[k] == 1 ? &b.powerOn : &b.staffOn;
                const char* lab = sw[k] == 0 ? (b.prodOn ? "Production: on" : "Production: off")
                                : sw[k] == 1 ? (b.powerOn ? "Power: on" : "Power: off")
                                             : (b.staffOn ? "Staffing: on" : "Staffing: off");
                if (Button(rb, lab, *flag, true, 12)) { *flag = !*flag; a.game.AssignWorkers(); a.unsaved = true; }
            }
            y += 30;
        }
    }
    Txt(TextFormat("%d tiles at height %d", (int)fp.size(), b.groundLevel), x, y, 14, UI_DIM); y += 20;
    if (DrawsWater(b.type)) {
        bool run = b.target >= 0 && !b.tankFull;
        Txt(b.target < 0 ? "Stopped: no pipeline to a tank facility" : b.tankFull ? "Stopped: the tanks are full" : TextFormat("Pumping %.1f units/s", b.PumpRate()),
            x, y, 16, run ? Rgb(130, 220, 130) : Rgb(240, 110, 90)); y += 22;
        if (b.target >= 0) { Txt(TextFormat("Pipeline: %d tiles, water takes %d s to arrive", b.pipeLen, b.pipeLen), x, y, 14, UI_TEXT); y += 18; }
        Txt(TextFormat("Water in the pipeline: %d units", (int)b.transit.size()), x, y, 14, UI_TEXT); y += 22;
        std::vector<int> body;
        a.game.WaterBody(a.selBld, body);
        int64_t left = 0;
        for (int t : body) { int tx = t % a.map.W, ty = t / a.map.W; left += a.map.At(tx, ty, a.map.Top(tx, ty) - 1).units; }
        int64_t full = (int64_t)body.size() * WATER_UNITS;
        Txt(TextFormat("Water body: %d tiles at height %d", (int)body.size(), b.groundLevel), x, y, 15, UI_TEXT); y += 18;
        Txt(TextFormat("Top layer left: %s units", Num(left).c_str()), x, y, 14, UI_TEXT); y += 17;
        DrawBar(x, y, iw, full > 0 ? (float)left / full : 0, Rgb(70, 150, 235)); y += 16;
        double rate = 0;  // everything drawing from this body (pumps and intakes)
        for (const Building& o : a.game.buildings) if (o.alive && DrawsWater(o.type) && o.groundLevel == b.groundLevel && std::find(body.begin(), body.end(), o.y * a.map.W + o.x) != body.end()) rate += o.PumpRate();
        double secs = rate > 0 ? (double)left / rate : 0;
        Txt(TextFormat("At this rate the water drops one tile in about %s", secs > 3600 * 48 ? TextFormat("%.0f days", secs / 86400) : secs > 3600 ? TextFormat("%.1f hours", secs / 3600) : TextFormat("%.0f minutes", secs / 60)),
            x, y, 14, UI_DIM); y += 17;
        Txt(b.type == B_INTAKE ? "Then the intake is destroyed and must be rebuilt." : "Then the pump is destroyed and must be rebuilt.", x, y, 14, UI_DIM); y += 20;
    } else if (MeltsIce(b.type)) {
        bool run = b.target >= 0 && !b.tankFull;
        Txt(b.target < 0 ? "Stopped: no pipeline to a tank facility" : b.tankFull ? "Stopped: the tanks are full" : TextFormat("Melting %.1f units/s", b.PumpRate()),
            x, y, 16, run ? Rgb(130, 220, 130) : Rgb(240, 110, 90)); y += 22;
        if (b.target >= 0) { Txt(TextFormat("Pipeline: %d tiles, water takes %d s to arrive", b.pipeLen, b.pipeLen), x, y, 14, UI_TEXT); y += 18; }
        Txt(TextFormat("Water in the pipeline: %d units", (int)b.transit.size()), x, y, 14, UI_TEXT); y += 22;
        Txt("Ice left under it (top tile of each)", x, y, 15, UI_TEXT); y += 18;
        int64_t least = INT64_MAX, all = 0;
        for (int t : fp) {
            int tx = t % a.map.W, ty = t / a.map.W;
            const Voxel& v = a.map.At(tx, ty, a.map.Top(tx, ty) - 1);
            int64_t u = v.mat == M_ICE ? v.units : 0;
            least = std::min(least, u); all += u;
            Txt(TextFormat("(%d, %d)", tx, ty), x, y, 13, UI_DIM);
            DrawBar(x + 70, y + 3, iw - 150, (float)u / WATER_UNITS, Rgb(190, 225, 245));
            std::string v2 = Num(u);
            Txt(v2.c_str(), x + iw - Measure(v2.c_str(), 13), y, 13, UI_TEXT);
            y += 17;
        }
        float rate = b.PumpRate();
        double secs = rate > 0 ? (double)least * (double)fp.size() / rate : 0;
        (void)secs;
        double all2 = rate > 0 ? (double)all / rate : 0;
        y = WrapTxt(b.type == B_ICEDRILL ? TextFormat("All the ice of its tile is gone in about %d minutes: then the tile disappears and the drill is destroyed (no refund).", (int)(all2 / 60))
                                         : TextFormat("It melts its 3 tiles in turn. All the ice is gone in about %d minutes: then the 3 tiles disappear and the boiler is destroyed (no refund).", (int)(all2 / 60)), x, y + 2, iw, 13, UI_DIM);
        y += 4;
    } else if (b.type == B_TANK) {
        Txt(TextFormat("Water %s / %s units", Num(b.water).c_str(), Num(b.WaterCap()).c_str()), x, y, 16, UI_TEXT); y += 20;
        DrawBar(x, y, iw, (float)b.water / b.WaterCap(), Rgb(70, 150, 235)); y += 18;
        int feeding = 0;
        for (const Building& o : a.game.buildings) if (o.alive && IsWaterSource(o.type) && o.target == a.selBld) feeding++;
        Txt(TextFormat("Fed by %d water source%s through pipelines", feeding, feeding == 1 ? "" : "s"), x, y, 14, UI_DIM); y += 20;
    } else if (b.type == B_PROCESSOR) {
        const char* stop = a.game.StopReason(b);
        const char* st = *stop ? stop : b.queue.empty() ? "Idle: no ore waiting"
                       : b.Total() + ORE_TO_MAT > b.Cap() ? "Paused: material storage is full"
                       : "Processing";
        Txt(st, x, y, 16, *stop ? Rgb(240, 110, 90) : b.queue.empty() ? UI_DIM : (b.Total() + ORE_TO_MAT > b.Cap() ? Rgb(240, 110, 90) : Rgb(130, 220, 130))); y += 22;
        Txt(TextFormat("Ore waiting %d / %d units", (int)b.queue.size(), PROC_ORE_CAP), x, y, 15, UI_TEXT); y += 18;
        DrawBar(x, y, iw, (float)b.queue.size() / PROC_ORE_CAP, Rgb(200, 150, 90)); y += 16;
        Txt(TextFormat("Current ore unit %d%%  (%.0f s per unit)", (int)(b.progress * 100), b.ProcessTime()), x, y, 15, UI_TEXT); y += 18;
        DrawBar(x, y, iw, b.progress, Rgb(120, 170, 230)); y += 18;
        y = DrawMaterials(x, y, iw, b.mat, b.Cap(), &a, a.selBld);
        if (Button(Rectangle{(float)x, (float)y, 150, 26}, "Trash all", false, b.Total() > 0, 15)) { a.game.Trash(a.selBld, -1, INT64_MAX); a.unsaved = true; }
        y += 32;
        y = WrapTxt("Counts in the colony stock: construction, machine shops and the rest take it straight from here once the warehouses run out. A road + transport moves what is left to a warehouse.", x, y, iw, 13, UI_DIM); y += 4;
    } else if (b.type == B_GREENHOUSE) {
        const char* st = a.game.GreenhouseStatus(a.selBld);
        Txt(*st ? st : "Growing food", x, y, 15, *st ? Rgb(240, 110, 90) : Rgb(130, 220, 130)); y += 22;
        Txt(TextFormat("Cycle %d%%  (%.0f s: %d + %d organics + %d nitrates + %d water -> %d food)", (int)(b.progress * 100), GROW_TIME, GROW_BASIC, GROW_COMPLEX, GROW_NITRATE, GROW_WATER, b.GrowFood()), x, y, 13, UI_TEXT); y += 17;
        DrawBar(x, y, iw, b.progress, Rgb(110, 200, 90)); y += 18;
        Game& g = a.game;
        const std::vector<int>& mem = g.Members(a.selBld);
        int nGh = 0, nFs = 0, gWater = 0, gWaterCap = 0;
        for (int m : mem) {
            if (g.buildings[m].type == B_GREENHOUSE) { nGh++; gWater += g.buildings[m].water; gWaterCap += GH_WATER_CAP; }
            else nFs++;
        }
        if (mem.size() > 1) {
            y = WrapTxt(TextFormat("Linked: %d greenhouse%s%s share stores and workers (%d of %d staffed); each grows on its own cycle.",
                                   nGh, nGh == 1 ? "" : "s", nFs ? TextFormat(" + %d food storage%s", nFs, nFs == 1 ? "" : "s") : "",
                                   g.GroupWorking(a.selBld), nGh), x, y, iw, 13, Rgb(150, 200, 255));
            y += 2;
        }
        int64_t bo = g.GMat(a.selBld, E_BASIC_ORG), bc = g.GOrgCap(a.selBld, E_BASIC_ORG);
        int64_t co = g.GMat(a.selBld, E_COMPLEX_ORG), cc = g.GOrgCap(a.selBld, E_COMPLEX_ORG);
        int64_t fo = g.GFood(a.selBld), fc = g.GFoodCap(a.selBld);
        Txt(TextFormat("Basic organics %s / %s", Num(bo).c_str(), Num(bc).c_str()), x, y, 14, COMP_COL[E_BASIC_ORG]); y += 17;
        DrawBar(x, y, iw, (float)bo / std::max<int64_t>(1, bc), COMP_COL[E_BASIC_ORG]); y += 14;
        Txt(TextFormat("Complex organics %s / %s", Num(co).c_str(), Num(cc).c_str()), x, y, 14, COMP_COL[E_COMPLEX_ORG]); y += 17;
        DrawBar(x, y, iw, (float)co / std::max<int64_t>(1, cc), COMP_COL[E_COMPLEX_ORG]); y += 14;
        int64_t no = g.GMat(a.selBld, E_NITRATE), nc = g.GOrgCap(a.selBld, E_NITRATE);
        Txt(TextFormat("Nitrates %s / %s", Num(no).c_str(), Num(nc).c_str()), x, y, 14, COMP_COL[E_NITRATE]); y += 17;
        DrawBar(x, y, iw, (float)no / std::max<int64_t>(1, nc), COMP_COL[E_NITRATE]); y += 14;
        Txt(TextFormat("Water %d / %d", gWater, gWaterCap), x, y, 14, COMP_COL[E_COUNT]); y += 17;
        DrawBar(x, y, iw, (float)gWater / std::max(1, gWaterCap), COMP_COL[E_COUNT]); y += 14;
        Txt(b.target < 0 ? "No pipeline to water tanks" : TextFormat("Pipeline to tanks: %d tiles (%d units on the way)%s", b.pipeLen, (int)b.transit.size(), b.tankFull ? ", tanks empty" : ""),
            x, y, 13, b.target < 0 ? Rgb(240, 110, 90) : UI_DIM); y += 20;
        Txt(TextFormat("Food %s / %s%s", Num(fo).c_str(), Num(fc).c_str(), nFs ? " (with its food storage)" : ""), x, y, 15, Rgb(140, 230, 110)); y += 18;
        DrawBar(x, y, iw, (float)fo / std::max<int64_t>(1, fc), Rgb(120, 210, 90)); y += 18;
        if (nFs) y = WrapTxt("Transports bring organics from warehouses and take the food from this group straight to living quarters (by road).", x, y, iw, 13, UI_DIM);
        else y = WrapTxt("Transports bring organics from warehouses and take the food to food storage (both by road). Touching greenhouses and food storages link up.", x, y, iw, 13, UI_DIM);
    } else if (b.type == B_QUARTERS) {
        const char* st = a.game.QuartersStatus(a.selBld);
        Txt(*st ? st : "Fine: the colony can grow here", x, y, 15, *st ? (strstr(st, "No food") || strstr(st, "No water") ? Rgb(250, 110, 90) : Rgb(240, 180, 90)) : Rgb(130, 220, 130)); y += 22;
        Txt(TextFormat("People %d / %d", b.residents, b.Homes()), x, y, 15, Rgb(220, 200, 250)); y += 18;
        DrawBar(x, y, iw, (float)b.residents / b.Homes(), Rgb(190, 150, 240)); y += 16;
        float eatS = b.residents * EAT_RATE, drinkS = b.residents * DRINK_RATE;
        auto left = [](double units, double perS) -> std::string {
            if (perS <= 0) return "-";
            double s2 = units / perS;
            return s2 >= 3600 ? TextFormat("%.1f h", s2 / 3600) : TextFormat("%d min %02d s", (int)s2 / 60, (int)s2 % 60);
        };
        Txt(TextFormat("Food %s / %s  (lasts %s)", Num(b.food).c_str(), Num(b.FoodCap()).c_str(), left((double)b.food, eatS).c_str()), x, y, 14, Rgb(140, 230, 110)); y += 17;
        DrawBar(x, y, iw, (float)b.food / b.FoodCap(), Rgb(120, 210, 90)); y += 14;
        Txt(TextFormat("Water %s / %s  (lasts %s)", Num(b.water).c_str(), Num(b.WaterCap()).c_str(), left((double)b.water, drinkS).c_str()), x, y, 14, COMP_COL[E_COUNT]); y += 17;
        DrawBar(x, y, iw, (float)b.water / b.WaterCap(), COMP_COL[E_COUNT]); y += 14;
        Txt(b.target < 0 ? "No pipeline to water tanks" : TextFormat("Pipeline to tanks: %d tiles%s", b.pipeLen, b.tankFull ? ", tanks empty" : ""),
            x, y, 13, b.target < 0 ? Rgb(240, 110, 90) : UI_DIM); y += 18;
        Txt(TextFormat("Uses %.1f food and %.1f water per minute", eatS * 60, drinkS * 60), x, y, 13, UI_DIM); y += 18;
        y = WrapTxt("Water comes by pipeline from water tanks. Transports bring food by road from food storage (or straight from a greenhouse).", x, y, iw, 13, UI_DIM);
    } else if (b.type == B_UNIVERSITY) {
        Game& g = a.game;
        const char* st = g.UniversityStatus(a.selBld);
        y = WrapTxt(*st ? st : TextFormat("Researching %s", TECH[g.research].name), x, y, iw, 15, *st ? Rgb(240, 150, 90) : Rgb(150, 200, 255));
        y += 2;
        Txt(TextFormat("Adds %.1f research points per second", b.ResearchRate()), x, y, 14, UI_TEXT); y += 18;
        if (g.research >= 0) {
            const TechSpec& t = TECH[g.research];
            float rate = g.ResearchRate();
            Txt(TextFormat("%s: %d / %d points", t.name, (int)g.techPoints[g.research], t.cost), x, y, 14, UI_TEXT); y += 17;
            DrawBar(x, y, iw, g.techPoints[g.research] / t.cost, Rgb(110, 160, 240)); y += 14;
            if (rate > 0) { int left = (int)((t.cost - g.techPoints[g.research]) / rate); Txt(TextFormat("About %d min %02d s left (all universities)", left / 60, left % 60), x, y, 13, UI_DIM); y += 18; }
            y = WrapTxt(("Uses in total: " + CostText(t.mat)).c_str(), x, y, iw, 13, UI_DIM);
            if (rate > 0) {
                Cost per{};
                for (int e = 0; e < E_COUNT; e++) per.m[e] = (int64_t)std::lround(t.mat.m[e] * rate * 60 / t.cost);
                y = WrapTxt(("Per minute: " + CostText(per)).c_str(), x, y, iw, 13, UI_DIM);
            }
        }
        if (Button(Rectangle{(float)x, (float)y + 2, (float)iw, 28}, "Open research (K)", false, true, 15)) a.showTech = true;
        y += 38;
        y = WrapTxt("Researchers come from the living quarters: connect it to one by road (or build it right next to one).", x, y, iw, 13, UI_DIM);
    } else if (IsPlant(b.type)) {
        Game& g = a.game;
        float can = g.PlantOutput(b);
        bool on = b.output > 0;
        Txt(on ? TextFormat("Giving %.0f kW", b.output) : (b.why.empty() ? "Idle: power not needed" : b.why.c_str()), x, y, 16,
            on ? Rgb(130, 220, 130) : b.why.empty() ? UI_DIM : Rgb(240, 110, 90)); y += 20;
        Txt(TextFormat("Could give %.0f kW now", can), x, y, 14, UI_TEXT); y += 17;
        DrawBar(x, y, iw, can > 0 ? b.output / can : 0, Rgb(240, 210, 90)); y += 16;
        const char* how = b.type == B_SOLAR ? "Free power by day, none at night. Weaker on planets (air) and towards the poles. Pair it with batteries."
                        : b.type == B_WIND ? "Free power, but gusty. Planets only; higher ground catches more wind."
                        : b.type == B_COMBUSTION ? TextFormat("Burns up to %.1f basic organics/s from the colony stock, only as much as is needed.", COMBUSTION_FUEL)
                        : b.type == B_FISSION ? TextFormat("Burns %.2f radioactives/s at full power and needs %.1f water/s of cooling by pipeline.", FISSION_FUEL, FISSION_WATER)
                        : TextFormat("Needs %.1f water/s (deuterium) by pipeline. No other fuel.", FUSION_WATER);
        y = WrapTxt(how, x, y, iw, 13, UI_DIM);
        if (b.type == B_FISSION || b.type == B_FUSION) {
            Txt(TextFormat("Water %s / %s", Num(b.water).c_str(), Num(b.WaterCap()).c_str()), x, y, 14, COMP_COL[E_COUNT]); y += 17;
            DrawBar(x, y, iw, (float)b.water / b.WaterCap(), COMP_COL[E_COUNT]); y += 14;
            Txt(b.target < 0 ? "No pipeline to water tanks" : TextFormat("Pipeline to tanks: %d tiles", b.pipeLen), x, y, 13, b.target < 0 ? Rgb(240, 110, 90) : UI_DIM); y += 18;
        }
        Txt(TextFormat("Colony: %.0f of %.0f kW needed is supplied", g.powerUsed, g.powerDemand), x, y, 13, UI_DIM); y += 18;
    } else if (b.type == B_BATTERY) {
        Txt(TextFormat("Charge %.1f / %.1f kWh", b.charge / 3600, BATTERY_CAP / 3600), x, y, 16, UI_TEXT); y += 20;
        DrawBar(x, y, iw, b.charge / BATTERY_CAP, Rgb(110, 230, 120)); y += 16;
        float fl = a.game.batteryFlow;
        Txt(fl > 0.5f ? TextFormat("All batteries charging at %.0f kW", fl) : fl < -0.5f ? TextFormat("All batteries giving %.0f kW", -fl) : "Batteries idle", x, y, 14, UI_TEXT); y += 18;
        y = WrapTxt(TextFormat("Stores spare power from solar arrays and wind turbines, gives it back when they fall short (up to %.0f kW each).", BATTERY_RATE), x, y, iw, 13, UI_DIM);
    } else if (b.type == B_LAUNCHER) {
        Game& g = a.game;
        Txt(b.why.empty() ? TextFormat("Preparing a rocket: %d%%", (int)(b.progress * 100)) : b.why.c_str(), x, y, 16, b.why.empty() ? Rgb(130, 220, 130) : Rgb(240, 150, 90)); y += 20;
        DrawBar(x, y, iw, b.progress, Rgb(240, 180, 60)); y += 16;
        Txt(TextFormat("Each rocket: %s units, %d s, %s water", Num(LAUNCH_PAYLOAD).c_str(), (int)LAUNCH_TIME, Num(LAUNCH_WATER).c_str()), x, y, 13, UI_DIM); y += 17;
        Txt(TextFormat("Water %s / %s", Num(b.water).c_str(), Num(b.WaterCap()).c_str()), x, y, 14, COMP_COL[E_COUNT]); y += 17;
        DrawBar(x, y, iw, (float)b.water / b.WaterCap(), COMP_COL[E_COUNT]); y += 14;
        Txt(b.target < 0 ? "No pipeline to water tanks" : TextFormat("Pipeline to tanks: %d tiles", b.pipeLen), x, y, 13, b.target < 0 ? Rgb(240, 110, 90) : UI_DIM); y += 20;
        float bw = (iw - 9) / 4.0f;
        auto choice = [&](int k, Rectangle rb) {  // k: -1 auto, material, or E_COUNT + part
            if (Button(rb, "", b.sel1 == k, true, 12)) { b.sel1 = k; a.unsaved = true; }
            const char* nm = k < 0 ? "Auto" : k < E_COUNT ? SHORT_NAME[k] : PART_SHORT[k - E_COUNT];
            Color col = k < 0 ? UI_TEXT : k < E_COUNT ? COMP_COL[k] : PART_COL[k - E_COUNT];
            Txt(nm, (int)(rb.x + (bw - Measure(nm, 12)) / 2), (int)rb.y + 3, 12, col);
            const char* sub = k < 0 ? "best" : k < E_COUNT ? TextFormat("%.0f VP", LAUNCH_PAYLOAD / 1000.0f * VP_PER_1000[k]) : TextFormat("%.0f VP", LAUNCH_PARTS * PART_VP[k - E_COUNT]);
            Txt(sub, (int)(rb.x + (bw - Measure(sub, 11)) / 2), (int)rb.y + 19, 11, UI_DIM);
        };
        Txt(TextFormat("Export machine parts (%d per rocket):", LAUNCH_PARTS), x, y, 14, UI_TEXT); y += 18;
        for (int k = -1; k < P_COUNT; k++) {
            int c = (k + 1) % 4, r = (k + 1) / 4;
            choice(k < 0 ? -1 : E_COUNT + k, Rectangle{x + c * (bw + 3), (float)(y + r * 40), bw, 36});
        }
        y += 84;
        Txt(TextFormat("or materials (%s units per rocket):", Num(LAUNCH_PAYLOAD).c_str()), x, y, 14, UI_TEXT); y += 18;
        for (int k = 0; k < E_COUNT; k++) {
            int c = k % 4, r = k / 4;
            choice(k, Rectangle{x + c * (bw + 3), (float)(y + r * 40), bw, 36});
        }
        y += 40 * ((E_COUNT + 3) / 4) + 4;
        y = WrapTxt("Auto sends the load worth the most points that the colony has in full (parts from the parts depots, materials from the warehouses).", x, y, iw, 12, UI_DIM);
        double tot = 0, totP = 0;
        for (int e = 0; e < E_COUNT; e++) tot += g.exported[e];
        for (int k = 0; k < P_COUNT; k++) totP += g.exportedParts[k];
        Txt(TextFormat("Exported so far: %s parts, %s material units", Num((int64_t)totP).c_str(), Num((int64_t)tot).c_str()), x, y, 13, UI_DIM); y += 18;
    } else if (b.type == B_CONVERTER) {
        Txt(b.why.empty() ? TextFormat("Converting: %d%%", (int)(b.progress * 100)) : b.why.c_str(), x, y, 16, b.why.empty() ? Rgb(130, 220, 130) : Rgb(240, 150, 90)); y += 20;
        DrawBar(x, y, iw, b.progress, Rgb(180, 140, 250)); y += 16;
        float bw = (iw - 15) / 6.0f;
        for (int pass = 0; pass < 2; pass++) {
            Txt(pass == 0 ? "From:" : "To:", x, y, 14, UI_TEXT); y += 18;
            for (int k = 0; k < E_COUNT; k++) {
                Rectangle rb = {x + k * (bw + 3), (float)y, bw, 24};
                int& sel = pass == 0 ? b.sel1 : b.sel2;
                const char* nm = TextFormat("%.4s", SHORT_NAME[k]);
                if (Button(rb, "", sel == k, true, 11)) {
                    std::string why = pass == 0 ? a.game.SetConvert(a.selBld, k, b.sel2) : a.game.SetConvert(a.selBld, b.sel1, k);
                    if (!why.empty()) SetStatus(a, why); else a.unsaved = true;
                }
                Txt(nm, (int)(rb.x + (bw - Measure(nm, 11)) / 2), (int)rb.y + 6, 11, COMP_COL[k]);
            }
            y += 30;
        }
        if (b.sel1 >= 0 && b.sel2 >= 0) {
            int out = (int)(CONVERT_BATCH * VP_PER_1000[b.sel1] / VP_PER_1000[b.sel2] * CONVERT_EFFICIENCY);
            y = WrapTxt(TextFormat("Every %d s: %s %s -> %s %s", (int)CONVERT_TIME, Num(CONVERT_BATCH).c_str(), ELEM_NAME[b.sel1], Num(out).c_str(), ELEM_NAME[b.sel2]), x, y, iw, 14, Rgb(200, 180, 255));
        }
        y = WrapTxt("Takes from and gives to the colony stock. Half of the value is lost (value = export points).", x, y, iw, 12, UI_DIM);
    } else if (b.type == B_FOODSTORE) {
        if (a.game.Linked(a.selBld)) {
            int64_t fo = a.game.GFood(a.selBld), fc = a.game.GFoodCap(a.selBld);
            int nGh = 0, nM = (int)a.game.Members(a.selBld).size();
            for (int m : a.game.Members(a.selBld)) if (a.game.buildings[m].type == B_GREENHOUSE) nGh++;
            if (nGh) y = WrapTxt(TextFormat("Part of a greenhouse group (%d buildings): it holds the group's food.", nM), x, y, iw, 13, Rgb(150, 200, 255));
            else y = WrapTxt(TextFormat("Linked with %d other food storage%s: they share one food stock.", nM - 1, nM == 2 ? "" : "s"), x, y, iw, 13, Rgb(150, 200, 255));
            y += 2;
            Txt(TextFormat("Group food %s / %s units", Num(fo).c_str(), Num(fc).c_str()), x, y, 16, UI_TEXT); y += 20;
            DrawBar(x, y, iw, (float)fo / std::max<int64_t>(1, fc), Rgb(120, 210, 90)); y += 18;
            Txt(TextFormat("This building: %s / %s", Num(b.food).c_str(), Num(b.FoodCap()).c_str()), x, y, 13, UI_DIM); y += 18;
            y = WrapTxt(nGh ? "Transports take food from here to living quarters." : "Transports bring food from greenhouses and take it to living quarters, from any of the linked storages.", x, y, iw, 13, UI_DIM);
        } else {
            Txt(TextFormat("Food %s / %s units", Num(b.food).c_str(), Num(b.FoodCap()).c_str()), x, y, 16, UI_TEXT); y += 20;
            DrawBar(x, y, iw, (float)b.food / b.FoodCap(), Rgb(120, 210, 90)); y += 18;
            y = WrapTxt("Stores food only. Transports bring it from greenhouses by road. Touching a greenhouse makes it part of that greenhouse; touching food storages share their food.", x, y, iw, 13, UI_DIM);
        }
    } else if (IsShop(b.type)) {
        Game& g = a.game;
        bool on = b.staffed && b.why.empty() && b.job >= 0;
        Txt(on ? TextFormat("Making %s: %d%%", PART_NAME[b.job], (int)(b.progress * 100)) : b.why.empty() ? "Idle" : b.why.c_str(), x, y, 15, on ? Rgb(130, 220, 130) : Rgb(240, 150, 90)); y += 20;
        DrawBar(x, y, iw, b.progress, b.job >= 0 ? PART_COL[b.job] : Rgb(120, 170, 230)); y += 16;
        Txt("Makes:", x, y + 4, 14, UI_TEXT);
        float bw = (iw - 50 - 6) / 3.0f;
        for (int k = -1; k < 2; k++) {
            int part = k < 0 ? -1 : ShopPart(b.type, k);
            Rectangle rb = {x + 50 + (k + 1) * (bw + 3), (float)y, bw, 24};
            if (Button(rb, k < 0 ? "Auto" : PART_SHORT[part], b.sel1 == part, true, 12)) { g.SetShopPart(a.selBld, part); a.unsaved = true; }
        }
        y += 30;
        for (int k = 0; k < 2; k++) {
            int part = ShopPart(b.type, k);
            y = SwatchRow(PART_COL[part], PART_NAME[part], TextFormat("%d s each", (int)PART_TIME[part]), x, y, iw);
            y = WrapTxt(("Uses " + CostText(PART_RECIPE[part])).c_str(), x + 16, y, iw - 16, 12, g.Afford(PART_RECIPE[part]).empty() ? UI_DIM : Rgb(250, 130, 110));
        }
        y += 4;
        Txt(TextFormat("Finished parts waiting %d / %d", (int)b.PartsTotal(), SHOP_PART_CAP), x, y, 15, UI_TEXT); y += 18;
        DrawBar(x, y, iw, (float)b.PartsTotal() / SHOP_PART_CAP, b.PartsTotal() >= SHOP_PART_CAP ? Rgb(230, 90, 70) : Rgb(120, 200, 120)); y += 14;
        for (int k = 0; k < 2; k++) {
            int part = ShopPart(b.type, k);
            y = Row(PART_NAME[part], TextFormat("%d here, %s in the colony", (int)b.parts[part], Num(g.PartStock(part)).c_str()), x, y, iw, PART_COL[part], 13);
        }
        y = WrapTxt("Takes materials from the colony stock (warehouses, then straight from foundries). Auto makes the part the colony has fewer of. Its finished parts count in the colony stock: assembly plants, upgrades and buildings use them straight from here once the depots run out; a road + transport takes the rest to a parts depot.", x, y + 2, iw, 12, UI_DIM);
    } else if (b.type == B_DEPOT) {
        Game& g = a.game;
        int n = (int)g.Members(a.selBld).size();
        if (n > 1) { y = WrapTxt(TextFormat("Linked with %d other depot%s: shared capacity.", n - 1, n == 2 ? "" : "s"), x, y, iw, 13, Rgb(150, 200, 255)); y += 2; }
        int64_t tot = g.GParts(a.selBld, -1), cap = g.GPartCap(a.selBld);
        Txt(TextFormat("Machine parts %s / %s", Num(tot).c_str(), Num(cap).c_str()), x, y, 15, UI_TEXT); y += 18;
        DrawBar(x, y, iw, cap > 0 ? (float)tot / cap : 0, tot >= cap ? Rgb(230, 90, 70) : Rgb(120, 200, 120)); y += 16;
        for (int k = 0; k < P_COUNT; k++) y = SwatchRow(PART_COL[k], PART_NAME[k], Num(g.GParts(a.selBld, k)).c_str(), x, y, iw);
        y = WrapTxt("Transports bring parts from machine shops. Assembly plants, upgrades and space launchers take them from here (lander parts first).", x, y + 4, iw, 12, UI_DIM);
    } else if (b.type == B_ASSEMBLY) {
        Game& g = a.game;
        bool on = b.job >= 0 && b.why.empty();
        Txt(on ? TextFormat("Building a %s: %d%%", UNIT_NAME[b.job % 16], (int)(b.progress * 100)) : b.why.empty() ? "Idle" : b.why.c_str(), x, y, 15, on ? Rgb(130, 220, 130) : Rgb(240, 150, 90)); y += 20;
        DrawBar(x, y, iw, b.progress, Rgb(240, 200, 90)); y += 16;
        if (b.job >= 0) {
            int t = b.job % 16, l = b.job / 16;
            Txt(TextFormat("%s level %d, %d s left", UNIT_NAME[t], l, (int)std::ceil((1 - b.progress) * g.AssemblyTime(t, l))), x, y, 13, UI_DIM);
            if (Button(Rectangle{(float)(x + iw - 70), (float)y - 3, 70, 22}, "Cancel", false, true, 12)) { g.CancelOrder(a.selBld, -1); a.unsaved = true; }
            y += 22;
        }
        Txt(TextFormat("Order list %d / %d", (int)b.orders.size(), ASSEMBLY_QUEUE), x, y, 15, UI_TEXT); y += 20;
        for (size_t k = 0; k < b.orders.size(); k++) {
            int t = b.orders[k] % 16, l = b.orders[k] / 16;
            Txt(TextFormat("%d. %s, level %d", (int)k + 1, UNIT_NAME[t], l), x + 6, y, 13, UI_TEXT);
            if (Button(Rectangle{(float)(x + iw - 24), (float)y - 2, 22, 19}, "x", false, true, 12)) { g.CancelOrder(a.selBld, (int)k); a.unsaved = true; break; }
            y += 20;
        }
        if (b.orders.empty()) { Txt("Nothing ordered", x + 6, y, 13, UI_DIM); y += 20; }
        Txt("Order here:", x, y, 14, UI_TEXT); y += 18;
        float bw = (iw - 6) / 3.0f;
        for (int t = 0; t < U_TYPE_COUNT; t++) {
            int lvl = std::min(a.placeLevel, g.MaxLevel(TK_UNIT, t));
            Rectangle rb = {x + t * (bw + 3), (float)y, bw, 26};
            if (Button(rb, lvl > 1 ? TextFormat("%s L%d", UNIT_NAME[t], lvl) : UNIT_NAME[t], false, (int)b.orders.size() < ASSEMBLY_QUEUE, 12)) {
                std::string why = g.OrderUnit(a.selBld, t, lvl);
                if (!why.empty()) SetStatus(a, why); else a.unsaved = true;
            }
        }
        y += 32;
        for (int t = 0; t < U_TYPE_COUNT; t++) {
            int lvl = std::min(a.placeLevel, g.MaxLevel(TK_UNIT, t));
            Cost c = g.BuildCost(TK_UNIT, t, lvl);
            y = WrapTxt(TextFormat("%s: %s", UNIT_NAME[t], CostText(c).c_str()), x, y, iw, 12, g.Afford(c).empty() ? UI_DIM : Rgb(250, 130, 110));
        }
        y = WrapTxt("Materials and parts are taken when a vehicle is started. It drives out onto a free tile next to the plant (a transport needs a road there). The level follows \"Order at level\" in the Vehicles tab.", x, y + 2, iw, 12, UI_DIM);
    } else if (b.type == B_WAREHOUSE) {
        Game& g = a.game;
        int want = -1;
        for (int m : g.Members(a.selBld)) if (g.buildings[m].sel1 >= 0) { want = g.buildings[m].sel1; break; }
        int n = (int)g.Members(a.selBld).size();
        if (n > 1) {
            y = WrapTxt(TextFormat("Linked with %d other warehouse%s: shared capacity and workers (open while any has workers).", n - 1, n == 2 ? "" : "s"),
                        x, y, iw, 13, Rgb(150, 200, 255));
            y += 2;
        }
        int64_t gm[E_COUNT];
        for (int e = 0; e < E_COUNT; e++) gm[e] = g.GMat(a.selBld, e);
        y = DrawMaterials(x, y, iw, gm, g.GCap(a.selBld), &a, a.selBld, want);
        Txt("Wanted material", x, y, 14, UI_TEXT); y += 18;
        float bw = (iw - 3 * 3) / 4.0f;
        for (int k = 0; k <= E_COUNT; k++) {
            Rectangle r = {x + (k % 4) * (bw + 3), (float)y + (k / 4) * 26, bw, 23};
            if (Button(r, k == 0 ? "None" : SHORT_NAME[k - 1], want == k - 1, true, 12)) {
                for (int m : g.Members(a.selBld)) g.buildings[m].sel1 = k - 1;
                a.unsaved = true;
            }
        }
        y += ((E_COUNT + 4) / 4) * 26 + 2;
        y = WrapTxt("Transports set to Auto or Balance even out warehouse stocks when they have nothing else to do. A wanted material is gathered here from the other warehouses first.", x, y, iw, 12, UI_DIM);
    } else {
        y = DrawMaterials(x, y, iw, b.mat, b.Cap(), &a, a.selBld);
    }
    return y;
}

static int DrawUnitPanel(App& a, int x, int y, int iw) {
    Unit& u = a.game.units[a.selUnit];
    Txt(TextFormat("%s #%d", UNIT_NAME[u.type], a.selUnit + 1), x, y, 20, UI_ACCENT); y += 24;
    y = DrawUpgrade(a, TK_UNIT, a.selUnit, u.type, u.level, x, y, iw);
    if (u.staffed) Txt(TextFormat("Crew: %d people", UNIT_STAFF[u.type]), x, y, 14, UI_DIM);
    else Txt(TextFormat("No crew: needs %d people (everyone is busy)", UNIT_STAFF[u.type]), x, y, 14, Rgb(250, 120, 100));
    y += 18;
    Txt(STATE_NAME[u.state], x, y, 16, UI_TEXT); y += 20;
    if (!u.note.empty()) { Txt(Fit(u.note, iw, 14).c_str(), x, y, 14, Rgb(240, 170, 90)); y += 18; }
    Txt(TextFormat("At (%d, %d), height %d", u.x, u.y, a.map.Top(u.x, u.y)), x, y, 14, UI_DIM); y += 20;
    if (u.type == U_HARVESTER) {
        Txt(TextFormat("Ore carried %d / %d units", (int)u.ore.size(), u.OreCap()), x, y, 15, UI_TEXT); y += 18;
        DrawBar(x, y, iw, (float)u.ore.size() / u.OreCap(), Rgb(200, 150, 90)); y += 18;
        if (u.digX >= 0) Txt(TextFormat("Digging column (%d, %d), now layer %d", u.digX, u.digY, a.map.Top(u.digX, u.digY) - 1), x, y, 14, UI_TEXT);
        else Txt("No dig target", x, y, 14, UI_DIM);
        y += 20;
        Txt("Right-click a ground tile to dig it.", x, y, 14, UI_DIM); y += 16;
        Txt(TextFormat("Climbs 1 height step, %d on roads.", CLIMB_ROAD), x, y, 14, UI_DIM); y += 22;
        if (u.pref >= 0 && a.game.buildings[u.pref].alive) {
            int num = 0;
            for (int k = 0; k <= u.pref; k++) if (a.game.buildings[k].alive && a.game.buildings[k].type == B_PROCESSOR) num++;
            Txt(TextFormat("Preferred: Foundry #%d (else the nearest free one)", num), x, y, 14, UI_TEXT);
        } else Txt("Preferred processor: none (uses the nearest)", x, y, 14, UI_DIM);
        y += 17;
        Txt("Right-click a processor to make it preferred.", x, y, 14, UI_DIM); y += 22;
        if (Button(Rectangle{(float)x, (float)y, 100, 26}, "Stop digging", false, u.digX >= 0, 14)) { u.digX = u.digY = -1; u.note.clear(); }
        if (Button(Rectangle{(float)(x + 106), (float)y, 100, 26}, "Clear pref.", false, u.pref >= 0, 14)) { u.pref = -1; a.unsaved = true; }
        y += 32;
    } else if (u.type == U_GRADER) {
        Txt(TextFormat("Fill carried %d / %d tiles", u.fill, u.FillCap()), x, y, 15, UI_TEXT); y += 18;
        DrawBar(x, y, iw, (float)u.fill / u.FillCap(), Rgb(200, 150, 90)); y += 18;
        if (u.gradeX >= 0) {
            int off = 0, tiles = 0;
            for (int ty = u.gradeY - u.gradeR; ty <= u.gradeY + u.gradeR; ty++)
                for (int tx = u.gradeX - u.gradeR - 1; tx <= u.gradeX + u.gradeR + 1; tx++)
                    if (tx >= 0 && ty >= 0 && tx < a.map.W && ty < a.map.H && HexDist(tx, ty, u.gradeX, u.gradeY) <= u.gradeR) {
                        tiles++; off += std::abs(a.map.GroundHeight(tx, ty) - u.gradeH);
                    }
            Txt(TextFormat("Levelling %d tiles around (%d, %d) to height %d", tiles, u.gradeX, u.gradeY, u.gradeH), x, y, 14, UI_TEXT); y += 17;
            Txt(TextFormat("%d height steps left, %.1f s each", off, u.GradeTime()), x, y, 14, UI_DIM); y += 20;
        } else { Txt("No area to level", x, y, 14, UI_DIM); y += 20; }
        Txt("Area size", x, y + 4, 14, UI_TEXT);
        static const char* AL[GRADE_MAX_RADIUS + 1] = {"1", "7", "19", "37"};
        float bw = (iw - 80 - 3 * GRADE_MAX_RADIUS) / (float)(GRADE_MAX_RADIUS + 1);
        for (int k = 0; k <= GRADE_MAX_RADIUS; k++)
            if (Button(Rectangle{x + 80 + k * (bw + 3), (float)y, bw, 24}, TextFormat(k ? "%s tiles" : "%s tile", AL[k]), u.gradeR == k, true, 12)) {
                u.gradeR = k; a.unsaved = true;
                if (u.gradeX >= 0 && u.state != S_GRADING) a.game.CommandGrade(a.selUnit, u.gradeX, u.gradeY);
            }
        y += 30;
        y = WrapTxt("Right-click a dry ground tile: the area around it is brought to that tile's height. Roads, pipelines, buildings and units are left alone.", x, y, iw, 13, UI_DIM);
        y += 4;
        if (Button(Rectangle{(float)x, (float)y, 100, 26}, "Stop", false, u.gradeX >= 0, 14)) { u.gradeX = u.gradeY = -1; u.state = S_IDLE; u.path.clear(); u.pathPos = 0; u.note.clear(); a.unsaved = true; }
        y += 32;
    } else {
        // job: one kind of cargo per trip
        Txt("Job", x, y + 4, 14, UI_TEXT);
        static const char* ML[JOB_COUNT + 1] = {"Auto", "Materials", "Organics", "Food", "Quarters", "Balance", "Parts"};
        float bw = (iw - 34 - 9) / 4.0f;
        for (int k = 0; k <= JOB_COUNT; k++) {
            Rectangle r = {(float)x + 34 + (k % 4) * (bw + 3), (float)y + (k / 4) * 27, bw, 24};
            if (Button(r, ML[k], u.mode == k - 1, true, 12)) { a.game.CommandPickup(a.selUnit, -1); a.game.SetTransportMode(a.selUnit, k - 1); a.unsaved = true; }
        }
        y += 58;
        bool busy = u.Cargo() > 0 || u.state == S_TO_PICKUP || u.state == S_LOADING || u.state == S_TO_DROP || u.state == S_DROPPING;
        const char* what = !busy ? "Looking for work" : u.job == JOB_MATERIALS ? "Trip: materials, processor to warehouse"
                         : u.job == JOB_ORGANICS ? "Trip: organics, warehouse to greenhouse"
                         : u.job == JOB_QUARTERS ? "Trip: food to living quarters"
                         : u.job == JOB_BALANCE ? "Trip: materials, warehouse to warehouse"
                         : u.job == JOB_PARTS ? "Trip: machine parts, shop to parts depot" : "Trip: food, greenhouse to food storage";
        Txt(what, x, y, 14, busy ? UI_TEXT : UI_DIM); y += 20;
        if (u.Cargo() > 0 && u.stuckLoadT > 1) {
            Txt(TextFormat("Nowhere to unload: dumps its load in %d s", (int)std::ceil(DUMP_TIME - u.stuckLoadT)), x, y, 13, Rgb(240, 170, 90)); y += 18;
        }
        if (u.pickup >= 0 && a.game.buildings[u.pickup].alive) {
            const Building& pb = a.game.buildings[u.pickup];
            int num = 0;
            for (int k = 0; k <= u.pickup; k++) if (a.game.buildings[k].alive && a.game.buildings[k].type == pb.type) num++;
            Txt(TextFormat("Picks up only at: %s #%d", BuildingLabel(pb.type), num), x, y + 4, 14, UI_ACCENT);
            if (Button(Rectangle{(float)(x + iw - 70), (float)y, 70, 24}, "Any", false, true, 13)) { a.game.CommandPickup(a.selUnit, -1); a.unsaved = true; }
            y += 28;
        } else {
            y = WrapTxt("Right-click a processor, warehouse, greenhouse, food storage or machine shop to pick up only there.", x, y, iw, 13, UI_DIM);
            y += 2;
        }
        if (u.food > 0) {
            Txt(TextFormat("Food %s / %s", Num(u.food).c_str(), Num(u.CargoCap()).c_str()), x, y, 15, Rgb(140, 230, 110)); y += 18;
            DrawBar(x, y, iw, (float)u.food / u.CargoCap(), Rgb(120, 210, 90)); y += 20;
        } else if (u.PartsCargo() > 0 || u.job == JOB_PARTS) {
            Txt(TextFormat("Machine parts %d / %d", (int)u.PartsCargo(), (int)u.PartsCap()), x, y, 15, UI_TEXT); y += 18;
            DrawBar(x, y, iw, (float)u.PartsCargo() / u.PartsCap(), Rgb(240, 190, 120)); y += 16;
            for (int k = 0; k < P_COUNT; k++) if (u.parts[k]) y = SwatchRow(PART_COL[k], PART_NAME[k], TextFormat("%d", (int)u.parts[k]), x, y, iw);
            y += 4;
        } else y = DrawMaterials(x, y, iw, u.mat, u.CargoCap());
        if (Button(Rectangle{(float)x, (float)y, 150, 26}, "Drop cargo", false, u.Cargo() > 0, 14)) {
            SetStatus(a, a.game.DropCargo(a.selUnit)); a.unsaved = true;
        }
        y += 30;
        y = WrapTxt("Unloads into a building next to it if one takes the load, otherwise dumps it on the ground. The transport then takes a new job.", x, y, iw, 12, UI_DIM);
        y += 2;
        Txt(TextFormat("Drives on roads only, %.1f s per tile.", a.game.StepTime(u)), x, y, 14, UI_DIM); y += 20;
    }
    if (Button(Rectangle{(float)x, (float)y, 150, 26}, "Remove (50% back)", false, true, 14)) {
        a.game.RemoveUnit(a.selUnit); a.selUnit = -1; a.unsaved = true;
    }
    return y + 32;
}

static void RecordSample(App& a) {
    Game& g = a.game;
    if (!a.hist.empty() && g.time < a.hist.back().t) a.hist.clear();
    if (!a.hist.empty() && g.time - a.hist.back().t < 5) return;
    Sample s{};
    s.t = g.time; s.pop = g.Population(); s.homes = g.Housing();
    for (int e = 0; e < E_COUNT; e++) s.stock[e] = g.Stock(e);
    for (int k = 0; k < P_COUNT; k++) s.parts[k] = g.PartStock(k);
    s.food = g.FoodStock();
    for (const Building& b : g.buildings) {
        if (!b.alive) continue;
        if (b.type == B_QUARTERS) { s.food += b.food; s.water += b.water; }
        if (b.type == B_TANK) s.water += b.water;
    }
    s.pUsed = g.powerUsed; s.pDemand = g.powerDemand; s.vp = (float)g.vp;
    a.hist.push_back(s);
    if (a.hist.size() > 360) a.hist.erase(a.hist.begin());
}
// ---------------------------------------------------------- right panel
// Header, then tabs: Selected, Colony, Stock, Power, Goals, Log. Each tab scrolls with the wheel.
enum PanelTab { PT_SELECT, PT_COLONY, PT_ALERTS, PT_STOCK, PT_POWER, PT_GOALS, PT_LOG, PT_COUNT };
static const char* PT_NAME[PT_COUNT] = {"Selected", "Colony", "Alerts", "Stock", "Power", "Goals", "Log"};
// gClip: clicks outside it are ignored (the scrolling panel)

static std::string Clock(double s) {
    int v = (int)std::max(0.0, s);
    return v >= 3600 ? TextFormat("%d h %02d min", v / 3600, v / 60 % 60) : v >= 60 ? TextFormat("%d min %02d s", v / 60, v % 60) : TextFormat("%d s", v);
}
static std::string Signed(double v) {  // +1,234 / -56
    std::string n = Num((int64_t)std::llround(std::fabs(v)));
    return (v > 0.5 ? "+" : v < -0.5 ? "-" : "") + n;
}

// Line chart of the recent history: one y axis, thin lines, legend when there are 2 series,
// a crosshair with the values under the mouse
struct ChartSeries { const char* name; Color col; std::function<float(const Sample&)> get; };
static int DrawChart(const App& a, int x, int y, int w, int h, const std::vector<ChartSeries>& S, const char* unit) {
    const auto& H = a.hist;
    if (S.size() >= 2) {  // legend
        int lx = x;
        for (const auto& c : S) {
            DrawRectangle(lx, y + 6, 12, 3, c.col);
            Txt(c.name, lx + 16, y, 12, UI_DIM);
            lx += 16 + Measure(c.name, 12) + 14;
        }
        y += 18;
    }
    Rectangle r = {(float)x, (float)y, (float)w, (float)h};
    DrawRectangleRec(r, Rgb(22, 24, 32));
    if (H.size() < 2) {
        const char* t = "Collecting data (a point every 5 s)...";
        Txt(t, x + (w - Measure(t, 12)) / 2, y + h / 2 - 8, 12, UI_DIM);
        return y + h + 6;
    }
    float lo = 1e30f, hi = -1e30f;
    for (const auto& smp : H) for (const auto& c : S) { hi = std::max(hi, c.get(smp)); lo = std::min(lo, c.get(smp)); }
    float pad = std::max((hi - lo) * 0.15f, std::max(1.0f, hi * 0.05f));
    hi += pad;
    lo = std::max(0.0f, lo - pad);
    // recessive grid: top and middle
    for (float f : {0.5f, 1.0f}) DrawLine(x, (int)(y + h - f * (h - 4)), x + w, (int)(y + h - f * (h - 4)), Rgb(44, 48, 62));
    std::string top = Units(hi) + (unit[0] ? std::string(" ") + unit : "");
    Txt(top.c_str(), x + 3, y + 1, 11, UI_DIM);
    Txt(Units(lo).c_str(), x + 3, y + h - 14, 11, UI_DIM);
    double t0 = H.front().t, t1 = H.back().t, span = std::max(1.0, t1 - t0);
    auto px = [&](double t) { return x + (float)((t - t0) / span) * (w - 2) + 1; };
    auto py = [&](float v) { return y + h - 2 - (v - lo) / (hi - lo) * (h - 6); };
    for (int si = (int)S.size() - 1; si >= 0; si--)  // the first series on top
        for (size_t k = 1; k < H.size(); k++)
            DrawLineEx(Vector2{px(H[k - 1].t), py(S[si].get(H[k - 1]))}, Vector2{px(H[k].t), py(S[si].get(H[k]))}, 2, S[si].col);
    const char* spanT = TextFormat("last %s", Clock(span).c_str());
    Txt(spanT, x + w - Measure(spanT, 11) - 3, y + h - 14, 11, UI_DIM);
    Vector2 mp = GetMousePosition();
    if (CheckCollisionPointRec(mp, r) && !Covered(mp)) {  // crosshair and values
        double t = t0 + (mp.x - x) / w * span;
        size_t k = 0;
        for (size_t i = 0; i < H.size(); i++) if (std::fabs(H[i].t - t) < std::fabs(H[k].t - t)) k = i;
        float cx = px(H[k].t);
        DrawLine((int)cx, y, (int)cx, y + h, Rgb(200, 205, 220, 120));
        std::vector<std::string> L;
        L.push_back(TextFormat("%s ago", Clock(t1 - H[k].t).c_str()));
        for (const auto& c : S) {
            DrawCircleV(Vector2{cx, py(c.get(H[k]))}, 4, c.col);
            DrawCircleLinesV(Vector2{cx, py(c.get(H[k]))}, 4, UI_PANEL);
            L.push_back(std::string(c.name) + ": " + Num((int64_t)std::llround(c.get(H[k]))) + (unit[0] ? std::string(" ") + unit : ""));
        }
        int tw = 0;
        for (auto& l : L) tw = std::max(tw, Measure(l.c_str(), 12));
        float bx = cx + 10 + tw + 14 > x + w ? cx - tw - 24 : cx + 10, by = (float)y + 4;
        DrawRectangleRounded(Rectangle{bx, by, (float)tw + 14, 16.0f * L.size() + 6}, 0.15f, 6, Rgb(10, 12, 18, 235));
        for (size_t i = 0; i < L.size(); i++) Txt(L[i].c_str(), (int)bx + 7, (int)by + 3 + 16 * (int)i, 12, i ? UI_TEXT : UI_DIM);
    }
    return y + h + 6;
}
// change per minute of a quantity over the last minute of history
static double PerMinute(const App& a, const std::function<float(const Sample&)>& get) {
    const auto& H = a.hist;
    if (H.size() < 2) return 0;
    const Sample& last = H.back();
    size_t k = 0;
    while (k + 1 < H.size() && H[k + 1].t <= last.t - 60) k++;
    double dt = last.t - H[k].t;
    return dt > 1 ? (get(last) - get(H[k])) * 60.0 / dt : 0;
}

static int DrawSelectTab(App& a, int x, int y, int iw) {
    Map& m = a.map;
    char buf[200];
    if (a.selSite >= 0 && a.playing) {  // a finished site becomes the building it was
        int sx = a.selSite % m.W, sy = a.selSite / m.W;
        if (a.game.SiteAt(sx, sy, SM_BUILDING | SM_ROAD | SM_PIPE) < 0) {
            a.selBld = a.game.occ[a.selSite];
            a.selSite = -1;
        }
    }
    if (a.selUnit >= 0) y = DrawUnitPanel(a, x, y, iw);
    else if (a.selBld >= 0) y = DrawBuildingPanel(a, x, y, iw);
    else if (a.selSite >= 0) {
        int sx = a.selSite % m.W, sy = a.selSite / m.W;
        int si = a.game.SiteAt(sx, sy, SM_BUILDING | SM_ROAD | SM_PIPE);
        const Site& st = a.game.sites[si];
        const char* what = st.kind == SITE_BUILDING ? BuildingLabel(st.type) : st.kind == SITE_ROAD ? "Road tile" : "Pipeline tile";
        Txt(TextFormat("Building site: %s", what), x, y, 20, UI_ACCENT); y += 24;
        if (st.kind == SITE_BUILDING) { Txt(TextFormat("Level %d", st.level), x, y, 15, UI_TEXT); y += 19; }
        int pos = 0;
        for (int k = 0; k < si; k++) pos++;
        Txt(st.active ? TextFormat("A crew is building it: %d%%, %d s left", (int)(st.Done() * 100), (int)std::ceil(st.left))
                      : TextFormat("Waiting for a crew (%d site%s ahead of it)", pos, pos == 1 ? "" : "s"),
            x, y, 15, st.active ? Rgb(240, 190, 90) : UI_DIM); y += 19;
        DrawBar(x, y, iw, st.Done(), Rgb(240, 180, 60)); y += 16;
        y = WrapTxt(TextFormat("%d crews at work: the lander's crew plus one for every %d people without a job. Sites are built oldest first.", a.game.Crews(), CREW_PEOPLE), x, y, iw, 13, UI_DIM);
        y += 4;
        if (Button(Rectangle{(float)x, (float)y, 200, 26}, "Cancel (all back)", false, true, 14)) {
            a.game.CancelSite(si, true); a.selSite = -1; a.unsaved = true;
        }
        y += 34;
    }
    else if (a.selX < 0) {
        y = WrapTxt(a.playing ? "Click a building, a unit, a building site or a tile to see it here." : "Click a tile to see what it holds.", x, y, iw, 15, UI_DIM);
        y += 6;
    } else {
        int s = m.Top(a.selX, a.selY);
        if (a.selZ >= m.D) a.selZ = m.D - 1;
        const Voxel& v = a.selZ >= 0 ? m.At(a.selX, a.selY, a.selZ) : m.At(a.selX, a.selY, 0);
        snprintf(buf, sizeof buf, "Tile (%d, %d)  layer %d  [column top %d]", a.selX, a.selY, a.selZ, s - 1);
        Txt(buf, x, y, 16, UI_TEXT); y += 22;
        if (v.mat == M_EMPTY) {
            Txt("Empty (above the surface)", x, y, 18, UI_DIM); y += 24;
        } else {
            Txt(MAT_NAME[v.mat], x, y, 20, v.mat == M_GROUND ? UI_TEXT : COMP_COL[E_COUNT]); y += 24;
            if (v.mat == M_BEDROCK) snprintf(buf, sizeof buf, "Bottom layer: cannot be harvested, never disappears");
            else if (v.mat == M_GROUND) snprintf(buf, sizeof buf, "%d ore units left (%s materials; tiles hold %d-%d)", v.units, Units((double)v.units * ORE_TO_MAT).c_str(), ORE_MIN, ORE_MAX);
            else snprintf(buf, sizeof buf, "%d units left (about %d)", v.units, WATER_UNITS);
            Txt(Fit(buf, iw, 15).c_str(), x, y, 15, UI_DIM); y += 22;
            int units = v.mat == M_BEDROCK ? ORE_UNITS : v.units;
            for (int c = 0; c < COMP_COUNT; c++) {
                int pm = c < E_COUNT ? v.pm[c] : v.WaterPm();
                if (c == E_COUNT && pm == 0) continue;
                Txt(COMP_NAME[c], x, y, 15, COMP_COL[c]);
                if (v.mat == M_GROUND || v.mat == M_BEDROCK)  // ground: what it gives once processed
                    snprintf(buf, sizeof buf, "%5.1f%%  %6s", pm / 10.0, Units((double)units * ORE_TO_MAT * pm / 1000.0).c_str());
                else snprintf(buf, sizeof buf, "%5.1f%%  %4d u", pm / 10.0, (int)std::lround(units * pm / 1000.0));
                Txt(buf, x + iw - Measure(buf, 15), y, 15, UI_TEXT);
                y += 17;
                DrawBar(x, y, iw, pm / 1000.0f, COMP_COL[c]);
                y += 15;
            }
        }
        // column strip: every layer of this column, bottom on the left
        y += 6;
        Txt("Column layers (bottom -> top), click one:", x, y, 14, UI_DIM); y += 18;
        int cw = std::max(3, std::min(16, iw / m.D));
        for (int z = 0; z < m.D; z++) {
            Rectangle r = {(float)(x + z * cw), (float)y, (float)(cw - 1), 22};
            const Voxel& lv = m.At(a.selX, a.selY, z);
            DrawRectangleRec(r, lv.mat == M_EMPTY ? Rgb(20, 22, 30) : VoxColor(m, lv, a.selX, a.selY, z));
            if (z == a.selZ) DrawRectangleLinesEx(Rectangle{r.x - 1, r.y - 2, r.width + 2, r.height + 4}, 2, UI_ACCENT);
            if (a.mode == VIEW_LAYER && z == a.layer) DrawRectangle((int)r.x, (int)r.y + 24, (int)r.width, 3, UI_TEXT);
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(GetMousePosition(), r) && !Covered(GetMousePosition())) a.selZ = z;
        }
        y += 34;
        if (a.playing) { Txt("To dig: select a harvester, right-click a tile.", x, y, 14, UI_DIM); y += 18; }
    }
    return y;
}

static int DrawColonyTab(App& a, int x, int y, int iw) {
    Game& g = a.game;
    int pop = g.Population(), house = g.Housing(), need = g.WorkersNeeded(), emp = g.Employed();
    y = Section("POPULATION", x, y, iw);
    Txt(TextFormat("%d", pop), x, y - 4, 30, Rgb(220, 200, 250));
    Txt(TextFormat("people, homes for %d", house), x + Measure(TextFormat("%d", pop), 30) + 16, y + 12, 15, UI_DIM);
    y += 38;
    DrawBar(x, y, iw, house > 0 ? (float)pop / house : 0, g.homeless ? Rgb(240, 110, 90) : Rgb(190, 150, 240)); y += 16;
    y = Row("Jobs filled", TextFormat("%d / %d", emp, need), x, y, iw, emp < need ? Rgb(250, 150, 100) : UI_TEXT);
    y = Row("Free people", TextFormat("%d", pop - emp), x, y, iw);
    if (g.homeless) y = Row("Homeless", TextFormat("%d", g.homeless), x, y, iw, Rgb(250, 120, 100));
    y = Row("Born / died", TextFormat("%d / %d", g.births, g.deaths), x, y, iw);
    bool growing = g.birthT > 0;
    y = Row("Growth", growing ? TextFormat("next person in %d s", (int)(BIRTH_TIME - g.birthT)) : "stopped (space, food, water)", x, y, iw, growing ? Rgb(130, 220, 130) : UI_DIM);
    y = Row("Difficulty", DIFFICULTY[g.difficulty].name, x, y, iw);
    y += 4;
    y = DrawChart(a, x, y, iw, 70, {{"People", Rgb(190, 150, 240), [](const Sample& s) { return (float)s.pop; }},
                                    {"Homes", Rgb(110, 120, 150), [](const Sample& s) { return (float)s.homes; }}}, "");

    y = Section("FOOD AND WATER", x, y, iw);
    int64_t food = g.FoodStock(), water = 0;
    for (const Building& b : g.buildings) {
        if (!b.alive) continue;
        if (b.type == B_QUARTERS) { food += b.food; water += b.water; }
        if (b.type == B_TANK) water += b.water;
    }
    double eat = pop * EAT_RATE * 60, drink = pop * DRINK_RATE * 60;
    double dFood = PerMinute(a, [](const Sample& s) { return (float)s.food; });
    double dWater = PerMinute(a, [](const Sample& s) { return (float)s.water; });
    y = Row("Food in store", Num(food).c_str(), x, y, iw, Rgb(140, 230, 110));
    y = Row("Eaten per minute", Num((int64_t)eat).c_str(), x, y, iw);
    y = Row("Change per minute", Signed(dFood).c_str(), x, y, iw, dFood < -0.5 ? Rgb(250, 150, 100) : UI_TEXT);
    if (dFood < -0.5) y = Row("Runs out in", Clock(food / -dFood * 60).c_str(), x, y, iw, Rgb(250, 150, 100));
    y += 4;
    y = Row("Water in store", Num(water).c_str(), x, y, iw, COMP_COL[E_COUNT]);
    y = Row("Drunk per minute", Num((int64_t)drink).c_str(), x, y, iw);
    y = Row("Change per minute", Signed(dWater).c_str(), x, y, iw, dWater < -0.5 ? Rgb(250, 150, 100) : UI_TEXT);
    if (dWater < -0.5) y = Row("Runs out in", Clock(water / -dWater * 60).c_str(), x, y, iw, Rgb(250, 150, 100));

    y = Section("CONSTRUCTION", x, y, iw);
    int act = 0;
    for (const Site& st : g.sites) act += st.active;
    y = Row("Crews", TextFormat("%d (1 + 1 per %d jobless)", g.Crews(), CREW_PEOPLE), x, y, iw);
    y = Row("Sites", TextFormat("%d, %d being built", (int)g.sites.size(), act), x, y, iw, g.sites.empty() ? UI_TEXT : Rgb(240, 190, 90));

    y = Section("BUILDINGS AND UNITS", x, y, iw);
    int cnt[B_TYPE_COUNT] = {}, ucnt[U_TYPE_COUNT] = {};
    for (const Building& b : g.buildings) if (b.alive) cnt[b.type]++;
    for (const Unit& u : g.units) if (u.alive) ucnt[u.type]++;
    int col = 0, half = (iw - 12) / 2;
    auto cell = [&](const char* name, int n) {
        int cx = x + col * (half + 12);
        Txt(Fit(name, half - 30, 13).c_str(), cx, y, 13, UI_DIM);
        const char* v = TextFormat("%d", n);
        Txt(v, cx + half - Measure(v, 13), y, 13, UI_TEXT);
        if (++col == 2) { col = 0; y += 17; }
    };
    for (int t = 0; t < B_TYPE_COUNT; t++) if (cnt[t]) cell(BuildingLabel(t), cnt[t]);
    for (int t = 0; t < U_TYPE_COUNT; t++) if (ucnt[t]) cell(UNIT_NAME[t], ucnt[t]);
    if (col) y += 17;
    return y;
}

static int DrawStockTab(App& a, int x, int y, int iw) {
    Game& g = a.game;
    y = Section("MATERIALS (colony stock)", x, y, iw);
    {
        int64_t inFoundries = 0;
        for (const Building& b : g.buildings) if (b.alive && b.type == B_PROCESSOR) inFoundries += b.Total();
        if (inFoundries) y = Row("Includes output waiting in foundries", Num(inFoundries).c_str(), x, y, iw, UI_DIM, 13);
    }
    Txt("Change per minute, and the last minutes", x, y, 12, UI_DIM); y += 18;
    for (int e = 0; e < E_COUNT; e++) {
        double d = PerMinute(a, [e](const Sample& s) { return (float)s.stock[e]; });
        std::string sub = Signed(d) + "/min";
        y = SwatchRow(COMP_COL[e], COMP_NAME[e], Num(g.Stock(e)).c_str(), x, y, iw, sub.c_str());
        // sparkline: its own scale (small multiples), no axis
        const auto& H = a.hist;
        if (H.size() >= 2) {
            float lo = 1e30f, hi = -1e30f;
            for (const auto& s : H) { lo = std::min(lo, (float)s.stock[e]); hi = std::max(hi, (float)s.stock[e]); }
            if (hi - lo < 1) { hi = lo + 1; }
            float w = (float)(iw - 16), h = 14;
            for (size_t k = 1; k < H.size(); k++) {
                float x0 = x + 16 + w * (k - 1) / (H.size() - 1), x1 = x + 16 + w * k / (H.size() - 1);
                float y0 = y + h - (H[k - 1].stock[e] - lo) / (hi - lo) * h, y1 = y + h - (H[k].stock[e] - lo) / (hi - lo) * h;
                DrawLineEx(Vector2{x0, y0}, Vector2{x1, y1}, 1.5f, Fade(COMP_COL[e], 0.8f));
            }
            y += (int)h + 6;
        } else y += 2;
    }
    y = Section("MACHINE PARTS (lander, depots and shops)", x, y, iw);
    for (int k = 0; k < P_COUNT; k++) {
        double d = PerMinute(a, [k](const Sample& s) { return (float)s.parts[k]; });
        std::string sub = Signed(d) + "/min";
        y = SwatchRow(PART_COL[k], PART_NAME[k], Num(g.PartStock(k)).c_str(), x, y, iw, sub.c_str());
    }
    int64_t inShops = 0;
    for (const Building& b : g.buildings) if (b.alive && IsShop(b.type)) inShops += b.PartsTotal();
    if (inShops) y = Row("Of which waiting in machine shops", Num(inShops).c_str(), x, y, iw, UI_DIM, 13);
    y = Section("STORAGE", x, y, iw);
    int64_t wh = 0, whCap = 0, water = 0, wCap = 0, fcap = 0, sup = 0, dp = 0, dCap = 0, supP = 0;
    for (const Building& b : g.buildings) {
        if (!b.alive) continue;
        if (b.type == B_WAREHOUSE) { whCap += b.Cap(); wh += b.Total(); }
        if (b.type == B_DEPOT) { dCap += DEPOT_CAP; dp += b.PartsTotal(); }
        if (b.type == B_TANK) { water += b.water; wCap += b.WaterCap(); }
        if (b.type == B_FOODSTORE) fcap += b.FoodCap();
    }
    for (int e = 0; e < E_COUNT; e++) sup += g.supplies[e];
    for (int k = 0; k < P_COUNT; k++) supP += g.supplyParts[k];
    auto store = [&](const char* name, int64_t v, int64_t cap, Color c) {
        y = Row(name, (Num(v) + " / " + Num(cap)).c_str(), x, y, iw);
        DrawBar(x, y, iw, cap > 0 ? (float)v / cap : 0, c); y += 15;
    };
    store("Warehouses", wh, whCap, Rgb(150, 160, 182));
    store("Parts depots", dp, dCap, Rgb(240, 190, 120));
    store("Water tanks", water, wCap, COMP_COL[E_COUNT]);
    store("Food storage", g.FoodStock(), fcap, Rgb(120, 210, 90));
    y = Row("Lander supplies left", TextFormat("%s units, %s parts", Num(sup).c_str(), Num(supP).c_str()), x, y, iw);
    y = WrapTxt("Building, research, machine shops and assembly plants take from the lander supplies first, then the warehouses (materials) and parts depots (parts).", x, y + 2, iw, 12, UI_DIM);
    return y;
}

static int DrawPowerTab(App& a, int x, int y, int iw) {
    Game& g = a.game;
    bool shortP = g.powerUsed + 0.5f < g.powerDemand;
    y = Section("POWER NOW", x, y, iw);
    const char* big = TextFormat("%.0f", g.powerUsed);
    Txt(big, x, y - 4, 30, shortP ? Rgb(250, 120, 100) : Rgb(240, 210, 90));
    Txt(TextFormat("of %.0f kW needed", g.powerDemand), x + Measure(big, 30) + 16, y + 12, 15, UI_DIM);
    y += 38;
    DrawBar(x, y, iw, g.powerDemand > 0 ? g.powerUsed / g.powerDemand : 1, shortP ? Rgb(240, 110, 90) : Rgb(240, 210, 90)); y += 16;
    if (shortP) y = WrapTxt("Not enough power: the least vital buildings have stopped (living quarters and water are served first).", x, y, iw, 12, Rgb(250, 150, 110));
    y = Row("Could supply", TextFormat("%.0f kW", g.powerSupply), x, y, iw);
    float cap = 0, ch = 0;
    for (const Building& b : g.buildings) if (b.alive && b.type == B_BATTERY) { cap += BATTERY_CAP; ch += b.charge; }
    if (cap > 0) {
        y = Row("Batteries", TextFormat("%.1f / %.1f kWh, %s", ch / 3600, cap / 3600,
                g.batteryFlow > 0.5f ? TextFormat("charging %.0f kW", g.batteryFlow) : g.batteryFlow < -0.5f ? TextFormat("giving %.0f kW", -g.batteryFlow) : "idle"), x, y, iw);
        DrawBar(x, y, iw, ch / cap, Rgb(110, 230, 120)); y += 15;
    }
    double ph = std::fmod(g.time, (double)DAY_LENGTH), half = DAY_LENGTH / 2.0;
    y = Row(g.Sun() > 0 ? "Day: sun" : "Night", g.Sun() > 0 ? TextFormat("%d%%, dusk in %s", (int)(g.Sun() * 100), Clock(half - ph).c_str())
                                                     : TextFormat("dawn in %s", Clock(DAY_LENGTH - ph).c_str()), x, y, iw);
    y = Row("Wind", a.map.body == BODY_PLANET ? TextFormat("%d%%", (int)(g.Wind() * 100)) : "none (no air)", x, y, iw);
    y += 4;
    y = DrawChart(a, x, y, iw, 70, {{"Used", Rgb(240, 210, 90), [](const Sample& s) { return s.pUsed; }},
                                    {"Needed", Rgb(240, 110, 90), [](const Sample& s) { return s.pDemand; }}}, "kW");

    y = Section("SOURCES", x, y, iw);
    float src[B_TYPE_COUNT] = {};
    int nsrc[B_TYPE_COUNT] = {};
    for (const Building& b : g.buildings) if (b.alive && IsPlant(b.type)) { src[b.type] += b.output; nsrc[b.type]++; }
    float mx = LANDER_POWER;
    for (int t = 0; t < B_TYPE_COUNT; t++) mx = std::max(mx, src[t]);
    mx = std::max(mx, -g.batteryFlow);
    auto bar = [&](const char* name, float v, Color c) {
        y = Row(name, TextFormat("%.0f kW", v), x, y, iw, UI_TEXT, 14);
        DrawBar(x, y, iw, v / mx, c); y += 14;
    };
    bar("Lander generator", LANDER_POWER, Rgb(170, 175, 190));
    static const int PLANTS[5] = {B_SOLAR, B_WIND, B_COMBUSTION, B_FISSION, B_FUSION};
    for (int t : PLANTS) if (nsrc[t]) bar(TextFormat("%s x%d", BuildingLabel(t), nsrc[t]), src[t], Rgb(240, 210, 90));
    if (g.batteryFlow < -0.5f) bar("Batteries", -g.batteryFlow, Rgb(110, 230, 120));

    y = Section("USERS", x, y, iw);
    float use[B_TYPE_COUNT] = {};
    int off[B_TYPE_COUNT] = {}, n[B_TYPE_COUNT] = {};
    for (const Building& b : g.buildings) {
        if (!b.alive || b.PowerUse() <= 0) continue;
        n[b.type]++;
        if (b.crew && b.powered) use[b.type] += b.PowerUse();
        else if (b.crew) off[b.type]++;
    }
    float mu = 1;
    for (int t = 0; t < B_TYPE_COUNT; t++) mu = std::max(mu, use[t]);
    for (int t = 0; t < B_TYPE_COUNT; t++) {
        if (!n[t]) continue;
        y = Row(TextFormat("%s x%d", BuildingLabel(t), n[t]), off[t] ? TextFormat("%.0f kW, %d without power", use[t], off[t]) : TextFormat("%.0f kW", use[t]),
                x, y, iw, off[t] ? Rgb(250, 130, 100) : UI_TEXT, 14);
        DrawBar(x, y, iw, use[t] / mu, Rgb(150, 160, 182)); y += 14;
    }
    return y;
}

static int DrawGoalsTab(App& a, int x, int y, int iw) {
    Game& g = a.game;
    y = Section("VICTORY POINTS", x, y, iw);
    const char* big = TextFormat("%.0f", g.vp);
    Txt(big, x, y - 4, 30, g.won ? Rgb(250, 210, 90) : UI_TEXT);
    Txt(TextFormat("of %d to win%s", g.vpTarget, g.won ? ": won!" : ""), x + Measure(big, 30) + 16, y + 12, 15, g.won ? Rgb(250, 210, 90) : UI_DIM);
    y += 38;
    DrawBar(x, y, iw, (float)std::min(1.0, g.vp / g.vpTarget), Rgb(250, 200, 80)); y += 16;
    int fromPeople = g.popHundreds * VP_PER_100_PEOPLE;
    y = Row("From people", TextFormat("%d", fromPeople), x, y, iw);
    y = Row("From exports", TextFormat("%.0f", g.vp - fromPeople), x, y, iw);
    int nextH = (g.popHundreds + 1) * 100;
    y = Row(TextFormat("Next +%d at %d people", VP_PER_100_PEOPLE, nextH), TextFormat("%d to go", std::max(0, nextH - g.Population())), x, y, iw);
    y += 4;
    y = DrawChart(a, x, y, iw, 60, {{"Points", Rgb(250, 200, 80), [](const Sample& s) { return s.vp; }}}, "");
    y = Section("EXPORTS (space launcher)", x, y, iw);
    double tot = 0;
    for (int k = 0; k < P_COUNT; k++) {
        tot += g.exportedParts[k];
        y = SwatchRow(PART_COL[k], PART_NAME[k], Num((int64_t)g.exportedParts[k]).c_str(), x, y, iw, TextFormat("%.1f VP each", PART_VP[k]));
    }
    for (int e = 0; e < E_COUNT; e++) {
        tot += g.exported[e];
        y = SwatchRow(COMP_COL[e], COMP_NAME[e], TextFormat("%s u", Num((int64_t)g.exported[e]).c_str()), x, y, iw,
                      TextFormat("%.0f VP per 1,000", VP_PER_1000[e]));
    }
    if (tot <= 0) y = WrapTxt("Nothing exported yet. Space launchers need Research methods 6.", x, y + 2, iw, 12, UI_DIM);

    y = Section("RESEARCH", x, y, iw);
    int done = 0;
    for (int t = 0; t < TECH_COUNT; t++) done += g.Researched(t);
    y = Row("Technologies", TextFormat("%d / %d", done, TECH_COUNT), x, y, iw);
    DrawBar(x, y, iw, (float)done / TECH_COUNT, Rgb(110, 160, 240)); y += 15;
    float rate = g.ResearchRate();
    y = Row("Research points", TextFormat("%.1f per second", rate), x, y, iw);
    if (g.research >= 0) {
        const TechSpec& t = TECH[g.research];
        y = Row("Now", Fit(t.name, iw - 60, 15).c_str(), x, y, iw, Rgb(150, 200, 255));
        DrawBar(x, y, iw, g.techPoints[g.research] / t.cost, Rgb(110, 160, 240)); y += 15;
        if (rate > 0) y = Row("Done in", Clock((t.cost - g.techPoints[g.research]) / rate).c_str(), x, y, iw);
        if (!g.researchWait.empty()) y = WrapTxt(("Paused: " + g.researchWait).c_str(), x, y, iw, 13, Rgb(240, 150, 90));
    } else y = Row("Now", "nothing", x, y, iw, UI_DIM);
    if (Button(Rectangle{(float)x, (float)y + 4, (float)iw, 28}, "Open research (K)", false, !g.setup, 15)) a.showTech = true;
    return y + 38;
}

// Alerts: everything that needs the player's attention, worst first. Click one to
// select the building or unit and move the view to it.
struct Alert { int sev; std::string text; int bld = -1, unit = -1; };  // sev: 2 urgent, 1 warning, 0 note
static int BldNum(const Game& g, int bi) {
    int n = 0;
    for (int k = 0; k <= bi; k++) if (g.buildings[k].alive && g.buildings[k].type == g.buildings[bi].type) n++;
    return n;
}
static std::string BldName(const Game& g, int bi) { return TextFormat("%s #%d", BuildingLabel(g.buildings[bi].type), BldNum(g, bi)); }
static void CollectAlerts(App& a, std::vector<Alert>& out) {
    Game& g = a.game;
    out.clear();
    if (!a.playing || g.setup) return;
    int pop = g.Population();
    // food and water: stock, trend and the living quarters that ran out
    int64_t food = g.FoodStock(), water = 0;
    for (const Building& b : g.buildings) {
        if (!b.alive) continue;
        if (b.type == B_QUARTERS) { food += b.food; water += b.water; }
        if (b.type == B_TANK) water += b.water;
    }
    double dFood = PerMinute(a, [](const Sample& s) { return (float)s.food; });
    double dWater = PerMinute(a, [](const Sample& s) { return (float)s.water; });
    if (pop > 0 && food <= 0) out.push_back({2, "Food shortage: no food left, people are starving"});
    else if (dFood < -0.5) {
        double mins = food / -dFood;
        if (mins < 15) out.push_back({mins < 4 ? 2 : 1, "Food shortage: food runs out in " + Clock(mins * 60) + " (" + Signed(dFood) + " per minute)"});
    }
    if (pop > 0 && water <= 0) out.push_back({2, "Water shortage: no water left, people are dying of thirst"});
    else if (dWater < -0.5) {
        double mins = water / -dWater;
        if (mins < 15) out.push_back({mins < 4 ? 2 : 1, "Water shortage: water runs out in " + Clock(mins * 60) + " (" + Signed(dWater) + " per minute)"});
    }
    for (size_t i = 0; i < g.buildings.size(); i++) {
        const Building& b = g.buildings[i];
        if (!b.alive || b.type != B_QUARTERS || b.residents <= 0) continue;
        const char* st = g.QuartersStatus((int)i);
        if (strstr(st, "No food")) out.push_back({2, BldName(g, (int)i) + ": no food delivered", (int)i});
        else if (strstr(st, "No water")) out.push_back({2, BldName(g, (int)i) + ": no water (needs a pipeline to tanks)", (int)i});
    }
    // power
    if (g.powerUsed + 0.5f < g.powerDemand) {
        int off = 0, first = -1;
        for (size_t i = 0; i < g.buildings.size(); i++)
            if (g.buildings[i].alive && g.buildings[i].crew && !g.buildings[i].powered) { off++; if (first < 0) first = (int)i; }
        out.push_back({2, TextFormat("Power outage: %.0f of %.0f kW, %d building%s stopped", g.powerUsed, g.powerDemand, off, off == 1 ? "" : "s"), first});
    }
    // people and work
    if (g.homeless > 0) out.push_back({1, TextFormat("%d homeless: build living quarters", g.homeless)});
    {
        int need = g.WorkersNeeded(), emp = g.Employed(), shortB = 0, first = -1;
        for (size_t i = 0; i < g.buildings.size(); i++)
            if (g.buildings[i].alive && !g.buildings[i].crew && BSPEC[g.buildings[i].type].staff > 0) { shortB++; if (first < 0) first = (int)i; }
        if (emp < need) out.push_back({1, TextFormat("Not enough workers: %d of %d jobs filled, %d building%s idle", emp, need, shortB, shortB == 1 ? "" : "s"), first});
    }
    // production that stopped
    for (size_t i = 0; i < g.buildings.size(); i++) {
        const Building& b = g.buildings[i];
        if (!b.alive || !b.staffed) continue;
        int bi = (int)i;
        if (b.type == B_GREENHOUSE && g.Leader(bi) == bi) {
            const char* st = g.GreenhouseStatus(bi);
            if (*st && !strstr(st, "workers")) out.push_back({strstr(st, "full") ? 0 : 1, BldName(g, bi) + ": " + st, bi});
        }
        if (b.type == B_PROCESSOR && b.Total() + ORE_TO_MAT > b.Cap()) out.push_back({1, BldName(g, bi) + " is full: it needs a transport to a warehouse", bi});
        if (b.type == B_WAREHOUSE && g.Leader(bi) == bi && g.GMat(bi, -1) >= g.GCap(bi) * 95 / 100) out.push_back({1, BldName(g, bi) + " is full: build or link another warehouse", bi});
        if (IsWaterSource(b.type) && b.target < 0) out.push_back({1, BldName(g, bi) + ": no pipeline to water tanks", bi});
        if ((IsPlant(b.type) || b.type == B_LAUNCHER || b.type == B_CONVERTER) && !b.why.empty() && !(b.type == B_SOLAR && g.Sun() <= 0))
            out.push_back({IsPlant(b.type) ? 1 : 0, BldName(g, bi) + ": " + b.why, bi});
        if (b.type == B_UNIVERSITY && b.target < 0) out.push_back({1, BldName(g, bi) + ": no road to living quarters", bi});
        if (IsShop(b.type) && !b.why.empty()) out.push_back({b.why.rfind("Full", 0) == 0 ? 1 : 0, BldName(g, bi) + ": " + b.why, bi});
        if (b.type == B_ASSEMBLY && !b.why.empty() && b.why.rfind("Idle", 0) != 0) out.push_back({b.why.find("ready") != std::string::npos ? 1 : 0, BldName(g, bi) + ": " + b.why, bi});
        if (b.type == B_DEPOT && g.Leader(bi) == bi && g.GParts(bi, -1) >= g.GPartCap(bi) * 95 / 100) out.push_back({1, BldName(g, bi) + " is full: build or link another parts depot", bi});
    }
    {   // the production chain is missing a link
        int shops = 0, depots = 0, plants = 0;
        for (const Building& b : g.buildings) if (b.alive) { shops += IsShop(b.type); depots += b.type == B_DEPOT; plants += b.type == B_ASSEMBLY; }
        if (shops && !depots) out.push_back({1, "Machine shops have no parts depot to send their parts to: build one"});
        if (!plants && g.time > 120) out.push_back({0, "No assembly plant: the colony can't make new vehicles"});
    }
    // research
    bool uni = false;
    for (const Building& b : g.buildings) if (b.alive && b.type == B_UNIVERSITY && b.staffed) uni = true;
    if (uni && g.research < 0) out.push_back({0, "Universities are idle: choose a technology (K)"});
    if (g.research >= 0 && !g.researchWait.empty()) out.push_back({1, "Research paused: waiting for " + g.researchWait});
    // vehicles that are stuck
    for (size_t i = 0; i < g.units.size(); i++) {
        const Unit& u = g.units[i];
        if (!u.alive || u.state != S_WAITING || u.note.empty()) continue;
        Alert al{0, std::string(TextFormat("%s #%d: ", UNIT_NAME[u.type], (int)i + 1)) + u.note};
        al.unit = (int)i;
        out.push_back(al);
    }
    std::stable_sort(out.begin(), out.end(), [](const Alert& l, const Alert& r) { return l.sev > r.sev; });
}
static int DrawAlertsTab(App& a, int x, int y, int iw) {
    std::vector<Alert> al;
    CollectAlerts(a, al);
    y = Section("ALERTS", x, y, iw);
    if (al.empty()) { Txt("All clear: nothing needs your attention.", x, y, 14, Rgb(130, 220, 130)); return y + 20; }
    static const Color SEV[3] = {{150, 190, 240, 255}, {250, 190, 90, 255}, {250, 110, 90, 255}};
    static const char* TAG[3] = {"NOTE", "WARNING", "URGENT"};
    for (const Alert& e : al) {
        int top = y;
        y = WrapTxt(e.text.c_str(), x + 12, y + 16, iw - 14, 13, UI_TEXT);
        Rectangle r = {(float)x - 2, (float)top - 2, (float)iw + 4, (float)(y - top + 2)};
        bool hot = CheckCollisionPointRec(GetMousePosition(), r) && (e.bld >= 0 || e.unit >= 0);
        if (hot) DrawRectangleRec(r, Rgb(255, 255, 255, 14));
        DrawRectangle(x, top, 4, y - top - 2, SEV[e.sev]);
        Txt(TAG[e.sev], x + 12, top, 11, SEV[e.sev]);
        if (hot && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {  // select it and look at it
            int tx, ty;
            if (e.bld >= 0) { const Building& b = a.game.buildings[e.bld]; a.selBld = e.bld; a.selUnit = -1; tx = b.x; ty = b.y; }
            else { const Unit& u = a.game.units[e.unit]; a.selUnit = e.unit; a.selBld = -1; tx = u.x; ty = u.y; }
            a.selSite = -1; a.selX = a.selY = a.selZ = -1;
            SetView(a);
            a.cam.target = Proj(PlanX(tx, ty), PlanY(ty), TileH(a, tx, ty));
        }
        y += 6;
    }
    Txt("Click an alert to go to it.", x, y + 2, 12, UI_DIM);
    return y + 20;
}

static int DrawLogTab(App& a, int x, int y, int iw) {
    y = Section("EVENTS (newest first)", x, y, iw);
    if (a.eventLog.empty()) { Txt("Nothing yet.", x, y, 14, UI_DIM); return y + 20; }
    for (int i = (int)a.eventLog.size() - 1; i >= 0; i--) {
        const auto& ev = a.eventLog[i];
        int s2 = (int)ev.first;
        Txt(TextFormat("%02d:%02d:%02d", s2 / 3600, s2 / 60 % 60, s2 % 60), x, y, 12, UI_DIM);
        bool bad = ev.second.find("died") != std::string::npos || ev.second.find("destroyed") != std::string::npos || ev.second.find("No ") == 0;
        bool good = ev.second.find("VICTORY") != std::string::npos || ev.second.find("victory points") != std::string::npos;
        y = WrapTxt(ev.second.c_str(), x + 62, y, iw - 62, 13, bad ? Rgb(250, 150, 110) : good ? Rgb(250, 210, 90) : UI_TEXT);
        y += 4;
    }
    return y;
}

static void DrawPanel(App& a) {
    Map& m = a.map;
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    int px = sw - PANEL_W, x = px + 14, y = TOP_H + 10, iw = PANEL_W - 28;
    DrawRectangle(px, TOP_H, PANEL_W, sh - TOP_H, UI_PANEL);
    DrawLine(px, TOP_H, px, sh, UI_LINE);
    char buf[200];

    // header: name, body and file
    Txt(Fit(m.name, iw, 20).c_str(), x, y, 20, UI_ACCENT); y += 26;
    snprintf(buf, sizeof buf, "%s, %d x %d tiles, heights %d-%d, %s", BODY[m.body].name, m.W, m.H, m.minH, m.maxH,
             m.hasWater ? TextFormat("water level %d", m.sea) : "no seas");
    Txt(Fit(buf, iw, 13).c_str(), x, y, 13, UI_DIM); y += 17;
    snprintf(buf, sizeof buf, "%s: %s%s   Seed %u", a.playing ? "Save" : "Map", a.mapPath.filename().string().c_str(), a.unsaved ? " *" : "", m.seed);
    Txt(Fit(buf, iw, 13).c_str(), x, y, 13, UI_DIM); y += 22;

    if (!a.playing) {
        DrawLine(x, y, x + iw, y, UI_LINE); y += 10;
        y = DrawSelectTab(a, x, y, iw);
        y += 6;
        DrawLine(x, y, x + iw, y, UI_LINE); y += 10;
    Txt("Harvestable on this map", x, y, 16, UI_TEXT); y += 22;
        for (int c = 0; c < COMP_COUNT; c++) {
            Txt(COMP_NAME[c], x, y, 14, COMP_COL[c]);
            std::string u = Units(a.totals[c]) + " units";
            Txt(u.c_str(), x + iw - Measure(u.c_str(), 14), y, 14, UI_TEXT);
            y += 16;
        }
        y += 4;
        snprintf(buf, sizeof buf, "Tiles: %ld ground, %ld ice, %ld water", a.tileCount[M_GROUND], a.tileCount[M_ICE], a.tileCount[M_WATER]);
        Txt(Fit(buf, iw, 14).c_str(), x, y, 14, UI_DIM);
        return;
    }
    // follow the selection: a new selection opens the Selected tab
    int64_t selKey = (int64_t)a.selBld * 7919 + (int64_t)a.selUnit * 104729 + (int64_t)a.selSite * 31 + a.selX * 131 + a.selY * 17 + a.selZ;
    bool any = a.selBld >= 0 || a.selUnit >= 0 || a.selSite >= 0 || a.selX >= 0;
    if (selKey != a.lastSelKey) { if (any) a.ptab = PT_SELECT; a.lastSelKey = selKey; }
    // tab strip
    float tw = (float)(iw + 4) / PT_COUNT;
    for (int t = 0; t < PT_COUNT; t++) {
        Rectangle r = {x - 2 + t * tw, (float)y, tw - 3, 26};
        if (Button(r, PT_NAME[t], a.ptab == t, true, 13)) { a.ptab = t; }
    }
    // warning dots on tabs that need attention
    Game& g = a.game;
    bool warn[PT_COUNT] = {};
    warn[PT_COLONY] = g.homeless > 0 || g.Employed() < g.WorkersNeeded();
    warn[PT_POWER] = g.powerUsed + 0.5f < g.powerDemand;
    warn[PT_GOALS] = g.won;
    std::vector<Alert> alerts;
    CollectAlerts(a, alerts);
    int worst = alerts.empty() ? -1 : alerts[0].sev;
    for (int t = 0; t < PT_COUNT; t++)
        if (warn[t]) DrawCircle((int)(x - 2 + t * tw + tw - 10), y + 6, 3.5f, t == PT_GOALS ? Rgb(250, 210, 90) : t == PT_ALERTS && worst < 2 ? Rgb(250, 190, 90) : Rgb(250, 120, 100));
    if (!alerts.empty()) {  // how many, on the tab itself
        const char* n = TextFormat("%d", (int)alerts.size());
        Txt(n, (int)(x - 2 + PT_ALERTS * tw + tw - 8 - Measure(n, 11)), y + 1, 11, worst >= 2 ? Rgb(250, 120, 100) : worst == 1 ? Rgb(250, 190, 90) : UI_DIM);
    }
    y += 34;
    // the tab's content, scrolled
    int top = y, bottom = sh - 6;
    Vector2 mp = GetMousePosition();
    float& sc = a.panelScroll[a.ptab];
    if (mp.x >= px && mp.y >= top && !Covered(mp)) sc -= GetMouseWheelMove() * 40;
    sc = std::clamp(sc, 0.0f, (float)std::max(0, a.panelContentH[a.ptab] - (bottom - top)));
    gClip = Rectangle{(float)px, (float)top, (float)PANEL_W, (float)(bottom - top)};
    BeginScissorMode(px, top, PANEL_W, bottom - top);
    int y0 = top - (int)sc;
    int y1 = a.ptab == PT_SELECT ? DrawSelectTab(a, x, y0, iw) : a.ptab == PT_COLONY ? DrawColonyTab(a, x, y0, iw) : a.ptab == PT_ALERTS ? DrawAlertsTab(a, x, y0, iw) : a.ptab == PT_STOCK ? DrawStockTab(a, x, y0, iw)
           : a.ptab == PT_POWER ? DrawPowerTab(a, x, y0, iw) : a.ptab == PT_GOALS ? DrawGoalsTab(a, x, y0, iw) : DrawLogTab(a, x, y0, iw);
    EndScissorMode();
    gClip = Rectangle{};
    a.panelContentH[a.ptab] = y1 - y0 + 10;
    if (a.panelContentH[a.ptab] > bottom - top) {  // scroll bar
        float frac = (float)(bottom - top) / a.panelContentH[a.ptab];
        float bh = (bottom - top) * frac, by = top + sc / a.panelContentH[a.ptab] * (bottom - top);
        DrawRectangleRounded(Rectangle{(float)(sw - 6), by, 4, bh}, 1, 4, Rgb(90, 96, 120));
    }
}

// ============================================================ terrain editing
static void TouchColumn(App& a, int idx) {  // remember the original column for undo
    if (a.strokeMark[idx]) return;
    a.strokeMark[idx] = 1;
    Stroke& st = a.undo.back();
    st.cols.push_back(idx);
    const Voxel* v = &a.map.vox[(size_t)idx * a.map.D];
    st.vox.insert(st.vox.end(), v, v + a.map.D);
}
static int ApplyBrush(App& a, int cx, int cy) {
    Map& m = a.map;
    std::vector<int> t;
    BrushTiles(m, cx, cy, a.brush, t);
    int lo = std::max(1, BODY[m.body].minH), hi = std::min(m.D, BODY[m.body].maxH);
    std::vector<int> target(t.size());
    for (size_t k = 0; k < t.size(); k++) {  // targets first, so smoothing reads the old heights
        int x = t[k] % m.W, y = t[k] / m.W, g = m.GroundHeight(x, y);
        switch (a.terrTool) {
            case TT_RAISE: target[k] = g + 1; break;
            case TT_LOWER: target[k] = g - 1; break;
            case TT_FLATTEN: target[k] = a.flatH; break;
            default: {
                int sum = g * 2, n = 2;  // the tile itself counts double
                for (int i = 0; i < 6; i++) {
                    int nx, ny;
                    if (EdgeNeighbour(m, x, y, i, nx, ny)) { sum += m.GroundHeight(nx, ny); n++; }
                }
                target[k] = (int)std::lround((double)sum / n);
            }
        }
        target[k] = std::clamp(target[k], lo, hi);
    }
    int changed = 0;
    for (size_t k = 0; k < t.size(); k++) {
        int x = t[k] % m.W, y = t[k] / m.W;
        if (target[k] == m.GroundHeight(x, y)) continue;
        TouchColumn(a, t[k]);
        m.SetGroundHeight(x, y, target[k]);
        changed++;
    }
    return changed;
}
static void BeginStroke(App& a, int tx, int ty) {
    a.undo.push_back(Stroke());
    if ((int)a.undo.size() > MAX_UNDO) a.undo.erase(a.undo.begin());
    a.strokeMark.assign((size_t)a.map.W * a.map.H, 0);
    a.flatH = a.map.GroundHeight(tx, ty);
    a.stroking = true;
    ApplyBrush(a, tx, ty);
    a.strokeNext = GetTime() + 0.25;
}
static void EndStroke(App& a) {
    a.stroking = false;
    if (a.undo.empty()) return;
    if (a.undo.back().cols.empty()) { a.undo.pop_back(); return; }
    a.unsaved = true;
    ComputeStats(a);
    SetStatus(a, TextFormat("%s: %d columns changed (Ctrl+Z to undo)", TT_NAME[a.terrTool], (int)a.undo.back().cols.size()));
}
static void UndoStroke(App& a) {
    if (a.stroking || a.undo.empty()) { if (a.undo.empty()) SetStatus(a, "Nothing to undo"); return; }
    Map& m = a.map;
    Stroke& st = a.undo.back();
    for (size_t k = 0; k < st.cols.size(); k++) {
        int idx = st.cols[k];
        std::copy(st.vox.begin() + k * m.D, st.vox.begin() + (k + 1) * m.D, m.vox.begin() + (size_t)idx * m.D);
        m.RecomputeTop(idx % m.W, idx / m.W);
    }
    m.revision++;
    a.undo.pop_back();
    a.unsaved = true;
    ComputeStats(a);
    SetStatus(a, TextFormat("Undone (%d more step%s)", (int)a.undo.size(), a.undo.size() == 1 ? "" : "s"));
}

// ============================================================ left side menu
struct ToolInfo { const char* name; const char* key; const Cost* cost; int icon; const char* desc; };
static ToolInfo InfoFor(int tool) {
    switch (tool) {
        case TOOL_ROAD: return {"Road", "2", &ROAD_COST, IC_ROAD, "Cost per tile. Transports drive on roads only. Harvesters climb up to 3 heights on a road (1 off road)."};
        case TOOL_PIPE: return {"Pipeline", "3", &PIPE_COST, IC_PIPE, "Cost per tile. Carries water from pumps to tanks at 1 tile per second. Runs under roads; units can't cross it elsewhere."};
        case TOOL_PROCESSOR: return {"Ore processor", "4", &BUILDING_COST[B_PROCESSOR], IC_PROCESSOR, "3x3 tiles of flat ground. Turns ore into materials, 10 s per ore unit, and stores up to 15,000."};
        case TOOL_WAREHOUSE: return {"Warehouse", "5", &BUILDING_COST[B_WAREHOUSE], IC_WAREHOUSE, "5x3 tiles of flat ground. Stores up to 100,000 materials brought by transports."};
        case TOOL_PUMP: return {"Water pump", "6", &BUILDING_COST[B_PUMP], IC_PUMP, "3 liquid water tiles at one height. Pumps 1 unit/s from the whole water body into a pipeline."};
        case TOOL_TANK: return {"Water tanks", "7", &BUILDING_COST[B_TANK], IC_TANK, "5 tiles of flat ground. Holds 100,000 units of water from connected pipelines."};
        case TOOL_HARVESTER: return {"Harvester", "8", &UNIT_COST[U_HARVESTER], IC_HARVESTER, "Digs ground tiles and brings the ore to an ore processor (its preferred one first). Made by an assembly plant."};
        case TOOL_TRANSPORT: return {"Transport", "9", &UNIT_COST[U_TRANSPORT], IC_TRANSPORT, "Drives on roads. Carries 3,000 units or 40 machine parts per trip, one kind at a time: materials to warehouses, organics to greenhouses, food, or parts from machine shops to parts depots. Made by an assembly plant."};
        case TOOL_GREENHOUSE: return {"Greenhouse", "0", &BUILDING_COST[B_GREENHOUSE], IC_GREENHOUSE, "4x2 tiles of flat ground. Every 30 s turns 250 basic + 50 complex organics and 30 water into 150 food. Needs a pipeline to water tanks and roads to a warehouse and a food storage."};
        case TOOL_QUARTERS: return {"Living quarters", "V", &BUILDING_COST[B_QUARTERS], IC_QUARTERS, "7 tiles of flat ground. Homes for 50 people. Needs a pipeline to water tanks and a road for transports bringing food. New people arrive every 30 s while there is space and 3 minutes of food and water."};
        case TOOL_UNIVERSITY: return {"University", "U", &BUILDING_COST[B_UNIVERSITY], IC_UNIVERSITY, "3x3 tiles of flat ground. Employs 8 researchers who make 1 research point per second. Must be connected to living quarters by road (or touch it). Choose what to research with K."};
        case TOOL_SOLAR: return {"Solar array", "", &BUILDING_COST[B_SOLAR], IC_SOLAR, "3x2 tiles. Up to 40 kW at noon, nothing at night (a day is 10 minutes). 25% less on planets (air) and less toward the poles. No workers, no fuel."};
        case TOOL_WIND: return {"Wind turbine", "", &BUILDING_COST[B_WIND], IC_WIND, "1 tile, planets only. Up to 25 kW in full wind, more on high ground; the wind comes and goes. No workers. Needs Pumping 3."};
        case TOOL_BATTERY: return {"Battery bank", "", &BUILDING_COST[B_BATTERY], IC_BATTERY, "3 tiles. Stores 5 kWh, charges from spare sun and wind power, gives up to 50 kW when power runs short (at night). Needs Tank engineering 2."};
        case TOOL_COMBUSTION: return {"Combustion plant", "", &BUILDING_COST[B_COMBUSTION], IC_COMBUSTION, "3x2 tiles, 4 workers. Steady 100 kW, day and night, burning up to 1.5 basic organics per second (only as much as needed). Needs Ore refining 2."};
        case TOOL_FISSION: return {"Fission reactor", "", &BUILDING_COST[B_FISSION], IC_FISSION, "3x3 tiles, 10 workers. 500 kW. Burns a little radioactive fuel and needs 1 water/s for cooling, by pipeline from water tanks. Needs machine parts and Ore refining 6."};
        case TOOL_FUSION: return {"Fusion reactor", "", &BUILDING_COST[B_FUSION], IC_FUSION, "7 tiles, 12 workers. 2,000 kW from 0.5 water/s (deuterium), by pipeline from water tanks. Very expensive. Needs Research methods 9."};
        case TOOL_LAUNCHER: return {"Space launcher", "", &BUILDING_COST[B_LAUNCHER], IC_LAUNCHER, "3x3 tiles, 10 workers, 200 kW. Exports 60 machine parts (or 5,000 units of a material) per rocket for victory points; parts are worth far more. A rocket takes 3 minutes and 2,000 water by pipeline. Needs Research methods 6."};
        case TOOL_CONVERTER: return {"Material converter", "", &BUILDING_COST[B_CONVERTER], IC_CONVERTER, "3x2 tiles, 6 workers, 150 kW. Turns 1,000 units of one material into another every 10 s, losing half the value. Needs Research methods 6."};
        case TOOL_BOILER: return {"Ice boiler", "I", &BUILDING_COST[B_BOILER], IC_BOILER, "3 ice tiles at one height. Melts 1.5 units/s of water from the ice under it only, into a pipeline. When the ice of all 3 tiles is used up, the tiles disappear and the boiler is destroyed."};
        case TOOL_INTAKE: return {"Water intake", "", &BUILDING_COST[B_INTAKE], IC_INTAKE, "1 liquid water tile, 1 worker, 6 kW. For ponds too small for a pump: draws 0.5 unit/s from the whole water body into a pipeline. Upgraded by Pumping research, like the pump. When the water drops one tile, it is destroyed."};
        case TOOL_ICEDRILL: return {"Ice drill", "", &BUILDING_COST[B_ICEDRILL], IC_ICEDRILL, "1 ice tile, 1 worker, 12 kW. For ice patches too small for a boiler: melts 0.75 unit/s from the ice of its own tile into a pipeline. Upgraded by Ice melting research, like the boiler. When its ice is used up, the tile disappears and the drill is destroyed."};
        case TOOL_GRADER: return {"Grader", "B", &UNIT_COST[U_GRADER], IC_GRADER, "Levels the ground during play. Drives off road. Right-click a tile: it brings the ground around that tile to the tile's height, cutting high spots and filling low ones with what it cut. Made by an assembly plant."};
        case TOOL_DEPOT: return {"Parts depot", "", &BUILDING_COST[B_DEPOT], IC_DEPOT, "4x2 tiles, 2 workers. Stores 2,000 machine parts brought by transports from machine shops. Parts only: warehouses hold materials. Touching depots share their stock."};
        case TOOL_FABSHOP: return {"Fabrication shop", "", &BUILDING_COST[B_FABSHOP], IC_FABSHOP, "3x3 tiles, 4 workers, 30 kW. Makes structural parts from the colony's materials: frames (6 s) and hull panels (8 s). Transports take them to a parts depot."};
        case TOOL_MECHSHOP: return {"Mechanical shop", "", &BUILDING_COST[B_MECHSHOP], IC_MECHSHOP, "3x3 tiles, 4 workers, 35 kW. Makes mechanical parts: gearboxes and hydraulics (10 s each). Transports take them to a parts depot."};
        case TOOL_ELECSHOP: return {"Electronics shop", "", &BUILDING_COST[B_ELECSHOP], IC_ELECSHOP, "3x2 tiles, 5 workers, 40 kW. Makes electrical parts: electric motors (12 s) and circuit boards (15 s, they need silicon and precious metals). Transports take them to a parts depot."};
        case TOOL_ASSEMBLY: return {"Assembly plant", "", &BUILDING_COST[B_ASSEMBLY], IC_ASSEMBLY, "4x3 tiles, 6 workers, 50 kW. Builds harvesters, transports and graders from materials and machine parts, one at a time, in the order you ask. New vehicles drive out next to it (transports onto a road)."};
        case TOOL_FOODSTORE: return {"Food storage", "F", &BUILDING_COST[B_FOODSTORE], IC_FOODSTORE, "3x2 tiles of flat ground. Holds 50,000 food brought by transports from greenhouses. Food only, no materials."};
    }
    return {"", "", nullptr, -1, ""};
}

// Word-wrapped text; returns the y below it
static int WrapTxt(const char* text, int x, int y, int w, int fs, Color c) {
    std::string line, word;
    const char* p = text;
    auto flush = [&]() { if (!line.empty()) { Txt(line.c_str(), x, y, fs, c); y += fs + 4; line.clear(); } };
    while (true) {
        if (*p == ' ' || *p == 0) {
            std::string tryLine = line.empty() ? word : line + " " + word;
            if (!line.empty() && Measure(tryLine.c_str(), fs) > w) { flush(); line = word; }
            else line = tryLine;
            word.clear();
            if (*p == 0) break;
        } else word += *p;
        p++;
    }
    flush();
    return y;
}

// Card with a picture, the name, key and a compact cost. Returns true when clicked.
static bool ToolCard(App& a, Rectangle r, int tool) {
    ToolInfo ti = InfoFor(tool);
    Vector2 mp = GetMousePosition();
    bool hot = CheckCollisionPointRec(mp, r), on = a.tool == tool;
    bool enabled = a.mode == VIEW_SURFACE;
    if (hot) a.hoverTool = tool;
    Color bg = on ? Rgb(40, 74, 116) : hot && enabled ? Rgb(52, 58, 76) : Rgb(40, 44, 58);
    DrawRectangleRounded(r, 0.12f, 8, bg);
    DrawRectangleRoundedLinesEx(r, 0.12f, 8, on ? 2.0f : 1.0f, on ? Rgb(110, 170, 235) : hot ? Rgb(110, 120, 150) : UI_LINE);
    float ps = r.height - 8;
    Rectangle pic = {r.x + 4, r.y + 4, ps, ps};
    DrawIcon(a, ti.icon, pic);
    DrawRectangleRoundedLinesEx(pic, 0.08f, 6, 1, Rgb(0, 0, 0, 120));
    int tx = (int)(pic.x + ps + 8), tw = (int)(r.x + r.width - tx - 4);
    Txt(Fit(ti.name, tw - 14, 16).c_str(), tx, (int)r.y + 4, 16, enabled ? UI_TEXT : UI_DIM);
    Txt(ti.key, (int)(r.x + r.width - 14), (int)r.y + 6, 13, UI_DIM);
    int y = (int)r.y + 26;
    int kind, type, lvl = ToolLevel(a, tool);
    Cost lc = ti.cost ? *ti.cost : Cost{};
    if (ToolThing(tool, kind, type)) {
        lc = a.game.BuildCost(kind, type, lvl);
        if (lvl > 1) Txt(TextFormat("L%d", lvl), (int)(r.x + r.width - 30), (int)r.y + 6, 13, UI_ACCENT);
    }
    if (a.game.setup) {
        WrapTxt("Free: part of the starting kit", tx, y, tw, 12, Rgb(170, 220, 170));
    } else if (ToolBuilding(tool) >= 0 && !a.game.Unlocked(ToolBuilding(tool))) {
        WrapTxt(TextFormat("Locked: needs %s", TECH[UnlockTech(ToolBuilding(tool))].name), tx, y, tw, 12, Rgb(250, 140, 110));
    } else if (ti.cost) {
        int shown = 0, lines = ((int)r.height - 30) / 15;
        int64_t np = PartsIn(lc);
        if (np > 0) lines--;  // keep a line for the parts
        for (int e = 0; e < E_COUNT; e++) {
            if (!lc.m[e]) continue;
            if (++shown > lines) break;  // as many lines as the card has room for
            bool enough = a.game.Stock(e) >= lc.m[e];
            Txt(TextFormat("%s %s", Num(lc.m[e]).c_str(), SHORT_NAME[e]), tx, y, 12, enough ? Rgb(170, 220, 170) : Rgb(250, 130, 110));
            y += 15;
        }
        if (np > 0) Txt(TextFormat("+ %d machine parts", (int)np), tx, y, 12, PartsOk(a.game, lc) ? Rgb(170, 220, 170) : Rgb(250, 130, 110));
    }
    return hot && enabled && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

// Vehicles tab: order harvesters, transports and graders from the assembly plants
static int DrawOrderCards(App& a, int x, int y, int w) {
    Game& g = a.game;
    int plants = 0, queued = 0;
    for (const Building& b : g.buildings) if (b.alive && b.type == B_ASSEMBLY) { plants++; queued += (int)b.orders.size() + (b.job >= 0); }
    TitleTxt("ORDER A VEHICLE", x, y, 14, UI_ACCENT); y += 22;
    if (!plants) { y = WrapTxt("Build an assembly plant first: vehicles are made there from materials and machine parts.", x, y, w, 13, Rgb(240, 170, 90)); y += 4; }
    else { y = WrapTxt(TextFormat("%d assembly plant%s, %d vehicle%s ordered. An order goes to the least busy plant.", plants, plants == 1 ? "" : "s", queued, queued == 1 ? "" : "s"), x, y, w, 12, UI_DIM); y += 2; }
    static const int UT[3] = {TOOL_HARVESTER, TOOL_TRANSPORT, TOOL_GRADER};
    for (int k = 0; k < 3; k++) {
        int type = ToolUnit(UT[k]);
        int lvl = std::min(a.placeLevel, g.MaxLevel(TK_UNIT, type));
        Cost c = g.BuildCost(TK_UNIT, type, lvl);
        Rectangle r = {(float)x, (float)y, (float)w, 58};
        bool hot = CheckCollisionPointRec(GetMousePosition(), r);
        if (hot) a.hoverTool = UT[k];
        DrawRectangleRounded(r, 0.12f, 8, hot ? Rgb(52, 58, 76) : Rgb(40, 44, 58));
        DrawRectangleRoundedLinesEx(r, 0.12f, 8, 1.0f, hot ? Rgb(110, 120, 150) : UI_LINE);
        Rectangle pic = {r.x + 4, r.y + 4, 50, 50};
        DrawIcon(a, InfoFor(UT[k]).icon, pic);
        int tx = x + 60;
        Txt(lvl > 1 ? TextFormat("%s L%d", UNIT_NAME[type], lvl) : UNIT_NAME[type], tx, (int)r.y + 3, 15, UI_TEXT);
        bool ok = g.Afford(c).empty();
        int64_t mats = 0;
        for (int e = 0; e < E_COUNT; e++) mats += c.m[e];
        Txt(TextFormat("%s materials", Num(mats).c_str()), tx, (int)r.y + 22, 12, UI_DIM);
        Txt(TextFormat("%d parts, %d s", (int)PartsIn(c), (int)g.AssemblyTime(type, lvl)), tx, (int)r.y + 37, 12, PartsOk(g, c) ? UI_DIM : Rgb(250, 130, 110));
        if (Button(Rectangle{r.x + r.width - 62, r.y + 16, 56, 26}, "Order", false, plants > 0, 13)) {
            std::string why = g.OrderUnit(-1, type, lvl);
            SetStatus(a, why.empty() ? TextFormat("%s ordered%s", UNIT_NAME[type], ok ? "" : " (it waits for materials and parts)") : why);
            if (why.empty()) a.unsaved = true;
        }
        y += 64;
    }
    // level of the vehicles ordered
    int maxL = 1;
    for (int t = 0; t < U_TYPE_COUNT; t++) maxL = std::max(maxL, g.MaxLevel(TK_UNIT, t));
    if (maxL > 1) {
        Txt("Order at level", x, y + 4, 14, UI_TEXT);
        if (Button(Rectangle{(float)(x + w - 96), (float)y, 28, 24}, "-", false, a.placeLevel > 1, 14)) a.placeLevel--;
        const char* ls = TextFormat("%d", std::min(a.placeLevel, maxL));
        Txt(ls, x + w - 54 - Measure(ls, 15) / 2, y + 3, 15, UI_ACCENT);
        if (Button(Rectangle{(float)(x + w - 28), (float)y, 28, 24}, "+", false, a.placeLevel < maxL, 14)) a.placeLevel = std::min(maxL, a.placeLevel + 1);
        y += 30;
    }
    return y;
}

static void DrawBuildMenu(App& a, int x, int y, int w) {
    Game& g = a.game;
    if (g.setup) {  // before the game starts: the starting kit, placed one item at a time
        TitleTxt("LANDING", x, y, 16, UI_ACCENT); y += 28;
        y = WrapTxt("Place the starting kit where your colony lands. Everything is free and ready at once.", x, y, w, 14, UI_TEXT);
        y += 4;
        for (int k = 0; k < g.KitCount(); k++) {
            const char* nm = KIT[k].kind == TK_BUILDING ? BSPEC[KIT[k].type].name : UNIT_NAME[KIT[k].type];
            bool done = k < g.kitStep, now = k == g.kitStep;
            DrawCircle(x + 7, y + 8, 5, done ? Rgb(120, 220, 130) : now ? UI_ACCENT : Rgb(60, 64, 80));
            Txt(nm, x + 18, y, 14, done ? Rgb(160, 210, 160) : now ? UI_TEXT : UI_DIM);
            if (done) Txt("placed", x + w - Measure("placed", 12), y + 2, 12, UI_DIM);
            y += 19;
        }
        y += 6;
        if (g.kitStep < g.KitCount()) {
            int tool = KitTool(g);
            if (ToolCard(a, Rectangle{(float)x, (float)y, (float)w, 76}, tool)) a.tool = tool;
            y += 82;
            const KitItem& k = KIT[g.kitStep];
            const char* tip = k.kind == TK_UNIT && k.type == U_TRANSPORT ? "Click a tile: a road tile comes with it. Build roads from there to the rest."
                            : k.kind == TK_UNIT ? "Click a tile near the ore you want to dig."
                            : k.type == B_QUARTERS ? "Leave room next to it for a pipeline to water tanks and a road for food."
                            : "Leave room around it for roads.";
            y = WrapTxt(tip, x, y, w, 13, UI_DIM);
            y += 4;
            if (k.kind == TK_BUILDING) {
                if (Button(Rectangle{(float)x, (float)y, (float)w, 28}, TextFormat("Rotate (R): %d deg", a.placeRot * 60), false, true, 14)) a.placeRot = (a.placeRot + 1) % 6;
                y += 34;
            }
        } else {
            y = WrapTxt("Everything is in place. Time starts when you land.", x, y, w, 14, Rgb(130, 220, 130));
            y += 4;
            if (Button(Rectangle{(float)x, (float)y, (float)w, 34}, "Land the colony", true, true, 16)) {
                g.Land(); a.tool = TOOL_SELECT; a.paused = false; a.cacheDirty = true; a.unsaved = true; a.tab = TAB_INFRA;
                return;
            }
            y += 42;
        }
        if (Button(Rectangle{(float)x, (float)y, (float)w, 28}, "Undo last placement", false, g.kitStep > 0, 14)) {
            g.UndoKit(); a.tool = KitTool(g); a.cacheDirty = true; a.unsaved = true; a.selUnit = a.selBld = -1;
        }
        y += 36;
        const DifficultySpec& d = DIFFICULTY[g.difficulty];
        WrapTxt(TextFormat("%s: %d people arrive with food and water for about %d minutes.", d.name, d.people, (int)d.minutes), x, y, w, 13, Rgb(220, 200, 250));
        return;
    }
    TitleTxt("BUILD", x, y, 16, UI_ACCENT); y += 28;
    int half = (w - 6) / 2;
    if (Button(Rectangle{(float)x, (float)y, (float)half, 30}, "1 Select", a.tool == TOOL_SELECT, true, 15)) a.tool = TOOL_SELECT;
    if (Button(Rectangle{(float)(x + half + 6), (float)y, (float)half, 30}, "X Bulldoze", a.tool == TOOL_BULLDOZE, a.mode == VIEW_SURFACE, 15)) a.tool = TOOL_BULLDOZE;
    if (CheckCollisionPointRec(GetMousePosition(), Rectangle{(float)(x + half + 6), (float)y, (float)half, 30})) a.hoverTool = TOOL_BULLDOZE;
    y += 40;
    int third = (w - 8) / 3;
    for (int t = 0; t < TAB_COUNT; t++) {
        Rectangle r = {(float)(x + (t % 3) * (third + 4)), (float)(y + (t / 3) * 30), (float)third, 26};
        if (Button(r, TAB_NAME[t], a.tab == t, true, 13)) a.tab = t;
    }
    y += 30 * ((TAB_COUNT + 2) / 3) + 6;
    DrawLine(x, y - 4, x + w, y - 4, UI_LINE);
    int cards = 0;
    for (int k = 0; k < 3; k++) cards += TAB_TOOLS[a.tab][k] >= 0;
    int ch = cards > 2 ? 76 : 94;
    for (int k = 0; k < 3; k++) {
        int tool = TAB_TOOLS[a.tab][k];
        if (tool < 0) continue;
        if (ToolCard(a, Rectangle{(float)x, (float)y, (float)w, (float)ch}, tool)) a.tool = a.tool == tool ? TOOL_SELECT : tool;
        y += ch + 6;
    }
    if (a.tab == TAB_VEHICLES) y = DrawOrderCards(a, x, y + 2, w) + 4;
    // details of the hovered (or selected) tool
    int show = a.hoverTool >= 0 ? a.hoverTool : a.tool;
    y += 4;
    if (a.mode != VIEW_SURFACE) { y = WrapTxt("Building tools work in the surface view (press L).", x, y, w, 14, Rgb(240, 170, 90)); return; }
    if (show == TOOL_BULLDOZE) { WrapTxt("Bulldoze: removes a building, road or pipeline. 50% of its cost comes back.", x, y, w, 14, UI_DIM); return; }
    if (show == TOOL_SELECT) { WrapTxt("Select a building or unit to see its details. Pick a tab to build.", x, y, w, 14, UI_DIM); return; }
    ToolInfo ti = InfoFor(show);
    int kind = TK_BUILDING, type = 0;
    if (ToolThing(a.tool, kind, type)) {  // level of the new one, up to what is researched
        int maxL = a.game.MaxLevel(kind, type);
        Txt("Build at level", x, y + 4, 14, UI_TEXT);
        Txt(", .", x, y + 22, 12, UI_DIM);
        int perRow = (MAX_LEVEL + 1) / 2, bw = std::min(30, (w - 104) / perRow - 3);
        for (int l = 1; l <= MAX_LEVEL; l++) {
            int col = (l - 1) % perRow, row = (l - 1) / perRow;
            Rectangle r = {(float)(x + w - (perRow - col) * (bw + 3) + 3), (float)(y + row * 25), (float)bw, 22};
            if (Button(r, TextFormat("%d", l), ToolLevel(a, a.tool) == l, l <= maxL, 13)) a.placeLevel = l;
        }
        y += 54;
        if (maxL < MAX_LEVEL) { Txt(TextFormat("Level %d needs research (K)", maxL + 1), x, y, 12, UI_DIM); y += 18; }
    }
    if (ToolBuilding(a.tool) >= 0) {  // turning the footprint while placing
        if (Button(Rectangle{(float)x, (float)y, (float)w, 28}, TextFormat("Rotate (R): %d deg", a.placeRot * 60), false, true, 14)) a.placeRot = (a.placeRot + 1) % 6;
        y += 36;
    }
    Txt(ti.name, x, y, 17, UI_ACCENT); y += 22;
    y = WrapTxt(ti.desc, x, y, w, 14, UI_TEXT);
    if (ti.cost) {
        int lvl = ToolLevel(a, show);
        bool thing = ToolThing(show, kind, type);
        Cost lc = thing ? a.game.BuildCost(kind, type, lvl) : *ti.cost;
        if (thing && lvl > 1) {
            y = WrapTxt(TextFormat("Level %d: %s", lvl, TECH[a.game.TechFor(kind, type, lvl)].effect), x, y + 2, w, 13, Rgb(150, 200, 255));
            y = WrapTxt(("Cost: " + CostText(lc)).c_str(), x, y, w, 12, UI_DIM);
        }
        std::string miss = a.game.Afford(lc);
        if (!miss.empty()) WrapTxt(miss.c_str(), x, y + 2, w, 13, Rgb(250, 130, 110));
    }
}

static bool TerrainCard(App& a, Rectangle r, int tt, int icon) {
    Vector2 mp = GetMousePosition();
    bool hot = CheckCollisionPointRec(mp, r), on = a.terrTool == tt, enabled = a.mode == VIEW_SURFACE;
    Color bg = on ? Rgb(40, 74, 116) : hot && enabled ? Rgb(52, 58, 76) : Rgb(40, 44, 58);
    DrawRectangleRounded(r, 0.12f, 8, bg);
    DrawRectangleRoundedLinesEx(r, 0.12f, 8, on ? 2.0f : 1.0f, on ? Rgb(110, 170, 235) : hot ? Rgb(110, 120, 150) : UI_LINE);
    float ps = r.height - 30;
    Rectangle pic = {r.x + (r.width - ps) / 2, r.y + 4, ps, ps};
    DrawIcon(a, icon, pic);
    // badge in the corner: up, down, level or wave
    Vector2 b = {pic.x + pic.width - 12, pic.y + 12};
    DrawCircleV(b, 11, Rgb(10, 12, 18, 220));
    Color bc = UI_ACCENT;
    if (tt == TT_RAISE) DrawTriangle(Vector2{b.x, b.y - 7}, Vector2{b.x - 6, b.y + 4}, Vector2{b.x + 6, b.y + 4}, bc);
    else if (tt == TT_LOWER) DrawTriangle(Vector2{b.x - 6, b.y - 4}, Vector2{b.x, b.y + 7}, Vector2{b.x + 6, b.y - 4}, bc);
    else if (tt == TT_FLATTEN) { DrawRectangle((int)b.x - 7, (int)b.y - 1, 14, 3, bc); DrawRectangle((int)b.x - 4, (int)b.y + 4, 8, 2, Shade(bc, 0.7f)); }
    else for (int k = 0; k < 12; k++) {
        float x0 = b.x - 6 + k, x1 = x0 + 1;
        DrawLineEx(Vector2{x0, b.y + 3 * std::sin(x0 - b.x)}, Vector2{x1, b.y + 3 * std::sin(x1 - b.x)}, 2, bc);
    }
    const char* label = TextFormat("%d %s", tt + 1, TT_NAME[tt]);
    Txt(label, (int)(r.x + (r.width - Measure(label, 15)) / 2), (int)(r.y + r.height - 24), 15, enabled ? UI_TEXT : UI_DIM);
    return hot && enabled && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void DrawTerrainMenu(App& a, int x, int y, int w) {
    TitleTxt("TERRAIN", x, y, 16, UI_ACCENT); y += 28;
    int half = (w - 6) / 2;
    if (Button(Rectangle{(float)x, (float)y, (float)w, 30}, "1 Inspect tiles", a.terrTool == TT_INSPECT, true, 15)) a.terrTool = TT_INSPECT;
    y += 38;
    static const int IC[TT_COUNT] = {-1, IC_RAISE, IC_LOWER, IC_FLATTEN, IC_SMOOTH};
    for (int t = 1; t < TT_COUNT; t++) {
        Rectangle r = {(float)(x + ((t - 1) % 2) * (half + 6)), (float)(y + ((t - 1) / 2) * 106), (float)half, 100};
        if (TerrainCard(a, r, t, IC[t])) a.terrTool = a.terrTool == t ? TT_INSPECT : t;
    }
    y += 214;
    Txt("Brush size", x, y + 5, 15, UI_TEXT);
    if (Button(Rectangle{(float)(x + w - 104), (float)y, 30, 28}, "-", false, a.brush > 0, 16)) a.brush--;
    const char* bs = TextFormat("%d", a.brush * 2 + 1);
    Txt(bs, x + w - 59 - Measure(bs, 16) / 2, y + 4, 16, UI_ACCENT);
    if (Button(Rectangle{(float)(x + w - 30), (float)y, 30, 28}, "+", false, a.brush < MAX_BRUSH, 16)) a.brush++;
    y += 36;
    if (Button(Rectangle{(float)x, (float)y, (float)half, 30}, "Undo", false, !a.undo.empty(), 15)) UndoStroke(a);
    if (Button(Rectangle{(float)(x + half + 6), (float)y, (float)half, 30}, a.unsaved ? "Save map *" : "Save map", false, a.unsaved, 15)) SaveMapFile(a);
    y += 40;
    static const char* HELP[TT_COUNT] = {
        "Click a tile to see what it is made of.",
        "Click or hold to raise the ground by 1 height. New ground copies the surface tile.",
        "Click or hold to lower the ground by 1 height. Seas refill up to the water level.",
        "Drag to set every tile to the height of the tile where you started. Use it to make room for buildings.",
        "Click or hold to even out bumps toward the average of the neighbours."};
    if (a.mode != VIEW_SURFACE) { WrapTxt("Terrain tools work in the surface view (press L).", x, y, w, 14, Rgb(240, 170, 90)); return; }
    y = WrapTxt(HELP[a.terrTool], x, y, w, 14, UI_DIM);
    WrapTxt(TextFormat("Heights %d to %d. Keys: 1-5 tools, comma / period brush size, Ctrl+Z undo.", BODY[a.map.body].minH, BODY[a.map.body].maxH), x, y + 4, w, 13, UI_DIM);
}

static void DrawSideMenu(App& a) {
    int sh = GetScreenHeight();
    DrawRectangle(0, TOP_H, SIDE_W, sh - TOP_H, UI_PANEL);
    DrawLine(SIDE_W - 1, TOP_H, SIDE_W - 1, sh, UI_LINE);
    a.hoverTool = -1;
    int x = 10, y = TOP_H + 10, w = SIDE_W - 20;
    if (a.playing) DrawBuildMenu(a, x, y, w);
    else DrawTerrainMenu(a, x, y, w);
}

static void LeaveView(App& a) {
    if (a.playing && a.unsaved) SaveGame(a);
    if (!a.playing && a.unsaved) SaveMapFile(a);  // terrain edits
    a.screen = SCR_MENU;
    ScanFiles(a);
}

static void SetMode(App& a, ViewMode m) { a.mode = m; a.cacheDirty = true; }
static void SetLayer(App& a, int l) {
    a.layer = std::clamp(l, 0, a.map.D - 1);
    if (a.selX >= 0) a.selZ = a.layer;
    SetMode(a, VIEW_LAYER);
}

static void UpdateView(App& a) {
    Map& m = a.map;
    SetView(a);
    if (a.askDifficulty) {  // the difficulty box is open: it takes the input
        if (IsKeyPressed(KEY_ESCAPE)) a.askDifficulty = false;
        return;
    }
    Rectangle view = ViewRect();
    Vector2 mouse = GetMousePosition();
    bool inView = CheckCollisionPointRec(mouse, view);
    bool techOver = a.showTech && CheckCollisionPointRec(mouse, TechRect());  // the research window takes the mouse
    float dt = GetFrameTime();
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);

    // camera
    Vector2 pan = {0, 0};
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) pan.x -= 1;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) pan.x += 1;
    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) pan.y -= 1;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) pan.y += 1;
    float speed = 700 * dt / a.cam.zoom * (shift ? 2.5f : 1);
    a.cam.target.x += pan.x * speed;
    a.cam.target.y += pan.y * speed;
    if (!techOver && (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE))) {
        Vector2 d = GetMouseDelta();
        a.cam.target.x -= d.x / a.cam.zoom;
        a.cam.target.y -= d.y / a.cam.zoom;
    }
    float wheel = GetMouseWheelMove();
    if (wheel != 0 && inView && !a.showTech) {  // while the research window is open, the wheel scrolls it only
        Vector2 wm = GetScreenToWorld2D(mouse, a.cam);
        a.cam.offset = mouse;
        a.cam.target = wm;
        a.cam.zoom = std::clamp(a.cam.zoom * std::pow(1.15f, wheel), 0.03f, 6.0f);
    }
    if (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)) a.cam.zoom = std::min(6.0f, a.cam.zoom * 1.25f);
    if (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)) a.cam.zoom = std::max(0.03f, a.cam.zoom / 1.25f);
    if (IsKeyPressed(KEY_HOME) || IsKeyPressed(KEY_C)) FitCamera(a);

    // view options
    if (IsKeyPressed(KEY_L) || IsKeyPressed(KEY_TAB)) SetMode(a, a.mode == VIEW_SURFACE ? VIEW_LAYER : VIEW_SURFACE);
    if (IsKeyPressed(KEY_PAGE_UP) || IsKeyPressed(KEY_RIGHT_BRACKET)) SetLayer(a, a.mode == VIEW_LAYER ? a.layer + 1 : a.layer);
    if (IsKeyPressed(KEY_PAGE_DOWN) || IsKeyPressed(KEY_LEFT_BRACKET)) SetLayer(a, a.mode == VIEW_LAYER ? a.layer - 1 : a.layer);
    if (IsKeyPressed(KEY_Q) || IsKeyPressedRepeat(KEY_Q)) Rotate(a, -PI / 6);  // 30 degree steps: the sprite angles
    if (IsKeyPressed(KEY_E) || IsKeyPressedRepeat(KEY_E)) Rotate(a, PI / 6);
    if (IsKeyPressed(KEY_R)) {
        if (a.playing && ToolBuilding(a.tool) >= 0) a.placeRot = (a.placeRot + (shift ? 5 : 1)) % 6;  // turn the building
        else Rotate(a, -a.angle);
    }
    if (IsKeyPressed(KEY_O)) { a.overlay = shift ? (a.overlay <= -1 ? E_COUNT : a.overlay - 1) : (a.overlay >= E_COUNT ? -1 : a.overlay + 1); a.cacheDirty = true; }
    if (IsKeyPressed(KEY_G)) a.grid = !a.grid;
    if (IsKeyPressed(KEY_F4) && gAtlas.id) { gTex = !gTex; SetStatus(a, gTex ? "Textures on (F4)" : "Textures off (F4): faster on old machines"); }
    if (IsKeyPressed(KEY_H)) { a.heightCol = !a.heightCol; a.cacheDirty = true; }
    if (IsKeyPressed(KEY_P) && a.playing) a.showPipes = !a.showPipes;
    if (IsKeyPressed(KEY_N) && a.playing) { a.showLabels = !a.showLabels; SetStatus(a, a.showLabels ? "Building labels on (N)" : "Building labels off (N)"); }
    if (IsKeyPressed(KEY_F3)) a.showFps = !a.showFps;
    if (IsKeyPressed(KEY_F6)) {
        gUseSprites = !gUseSprites;
        SetStatus(a, !SpritesReady() ? "No sprite library loaded (assets/sprites)" : gUseSprites ? "Pre-rendered graphics on (F6)" : "Pre-rendered graphics off (F6): classic drawing");
    }
    if (a.playing && IsKeyPressed(KEY_F5)) SaveGame(a);
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (a.showTech) a.showTech = false;
        else if (a.tool != TOOL_SELECT) a.tool = TOOL_SELECT;
        else if (!a.playing && a.terrTool != TT_INSPECT) a.terrTool = TT_INSPECT;
        else { LeaveView(a); return; }
    }

    if (a.playing) {
        static const KeyboardKey TK[TOOL_COUNT] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE, KEY_SIX, KEY_SEVEN, KEY_EIGHT, KEY_NINE, KEY_X, KEY_ZERO, KEY_F, KEY_V, KEY_U, KEY_B, KEY_I,
                                                    KEY_NULL, KEY_NULL, KEY_NULL, KEY_NULL, KEY_NULL, KEY_NULL, KEY_NULL, KEY_NULL};
        for (int t = 0; t < TOOL_COUNT; t++) {
            if (TK[t] == KEY_NULL || !IsKeyPressed(TK[t])) continue;
            if (ToolUnit(t) >= 0 && !a.game.setup) { a.tab = TAB_VEHICLES; continue; }  // vehicles are ordered, not placed
            a.tool = t;
            if (TabOf(t) >= 0) a.tab = TabOf(t);
        }
        if (a.game.setup && a.tool != TOOL_SELECT) a.tool = KitTool(a.game);  // only the starting kit before landing
        if (IsKeyPressed(KEY_SPACE)) a.paused = !a.paused;
        if (IsKeyPressed(KEY_K) && !a.game.setup) a.showTech = !a.showTech;
        if (IsKeyPressed(KEY_COMMA)) a.placeLevel = std::max(1, ToolLevel(a, a.tool) - 1);
        if (IsKeyPressed(KEY_PERIOD)) a.placeLevel = std::min(MAX_LEVEL, ToolLevel(a, a.tool) + 1);
        if (IsKeyPressed(KEY_T)) a.speed = a.speed == 1 ? 2 : a.speed == 2 ? 4 : 1;
        if (IsKeyPressed(KEY_DELETE) && a.selUnit >= 0) { a.game.RemoveUnit(a.selUnit); a.selUnit = -1; a.unsaved = true; }
        // simulation, in small steps
        if (!a.paused) {
            float left = std::min(dt, 0.1f) * a.speed;
            while (left > 0) { float st = std::min(left, 0.05f); a.game.Update(st); left -= st; }
            a.unsaved = true;
        }
        if (a.selUnit >= 0 && !a.game.units[a.selUnit].alive) a.selUnit = -1;
        if (a.selBld >= 0 && !a.game.buildings[a.selBld].alive) a.selBld = -1;
        if (GetTime() - a.statsTime > 2) { ComputeStats(a); a.statsTime = GetTime(); }
    }
    if (!a.playing) {  // terrain editor keys
        static const KeyboardKey TK[TT_COUNT] = {KEY_ONE, KEY_TWO, KEY_THREE, KEY_FOUR, KEY_FIVE};
        for (int t = 0; t < TT_COUNT; t++) if (IsKeyPressed(TK[t])) a.terrTool = t;
        if (IsKeyPressed(KEY_COMMA)) a.brush = std::max(0, a.brush - 1);
        if (IsKeyPressed(KEY_PERIOD)) a.brush = std::min(MAX_BRUSH, a.brush + 1);
        if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) && IsKeyPressed(KEY_Z)) UndoStroke(a);
    }
    if (!a.game.events.empty()) {
        SetStatus(a, a.game.events.back());
        for (const auto& e : a.game.events) a.eventLog.push_back({a.game.time, e});
        if (a.eventLog.size() > 200) a.eventLog.erase(a.eventLog.begin(), a.eventLog.end() - 200);
        a.game.events.clear();
    }
    if (a.playing && !a.game.setup) RecordSample(a);
    if (m.revision != a.seenRevision) { a.seenRevision = m.revision; a.cacheDirty = true; }
    if (a.game.layoutRev != a.seenLayout) { a.seenLayout = a.game.layoutRev; a.cacheDirty = true; }

    if (a.playing && CheckCollisionPointRec(mouse, Rectangle{view.x + view.width - 170, (float)TOP_H + 30, 170, 36})) inView = false;
    if (mouse.y > GetScreenHeight() - 24) inView = false;  // help line
    if (a.showTech && CheckCollisionPointRec(mouse, TechRect())) inView = false;  // the research window is on top
    int tx = -1, ty = -1;
    bool onTile = inView && PickTile(a, GetScreenToWorld2D(mouse, a.cam), tx, ty);
    a.hovX = onTile ? tx : -1;
    a.hovY = onTile ? ty : -1;

    // terrain editing (map viewer only)
    bool editing = !a.playing && a.mode == VIEW_SURFACE && a.terrTool != TT_INSPECT;
    if (a.stroking && (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) || !editing)) EndStroke(a);
    if (editing) {
        if (onTile && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) BeginStroke(a, tx, ty);
        else if (onTile && a.stroking) {
            if (a.terrTool == TT_FLATTEN) ApplyBrush(a, tx, ty);
            else if (GetTime() >= a.strokeNext) { ApplyBrush(a, tx, ty); a.strokeNext = GetTime() + 0.25; }
        }
        return;
    }

    // right click (without dragging) = command for the selected unit
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) { a.rightPress = mouse; a.rightMoved = false; }
    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) && (std::fabs(mouse.x - a.rightPress.x) + std::fabs(mouse.y - a.rightPress.y) > 6)) a.rightMoved = true;
    if (IsMouseButtonReleased(MOUSE_BUTTON_RIGHT) && !a.rightMoved) {
        if (a.tool != TOOL_SELECT) a.tool = TOOL_SELECT;
        else if (a.playing && onTile && a.selUnit >= 0) {
            Unit& u = a.game.units[a.selUnit];
            int ob = a.game.occ[(size_t)ty * m.W + tx];
            if (u.type == U_HARVESTER && ob >= 0 && a.game.buildings[ob].type == B_PROCESSOR) {
                a.game.CommandPrefer(a.selUnit, ob);
                SetStatus(a, "Harvester: this ore processor is now its preferred one");
                a.unsaved = true;
            } else if (u.type == U_GRADER) {
                std::string r = a.game.CommandGrade(a.selUnit, tx, ty);
                SetStatus(a, r.empty() ? TextFormat("Grader: levelling around (%d, %d) to height %d", tx, ty, u.gradeH) : "Grader: " + r);
                a.unsaved = true;
            } else if (u.type == U_HARVESTER) {
                std::string r = a.game.CommandDig(a.selUnit, tx, ty);
                SetStatus(a, r.empty() ? TextFormat("Harvester: digging column (%d, %d)", tx, ty) : "Harvester: " + r);
                a.unsaved = true;
            } else if (ob >= 0) {  // transport: collect only at this facility (again to clear)
                bool same = u.pickup == ob;
                std::string r = a.game.CommandPickup(a.selUnit, same ? -1 : ob);
                if (!r.empty()) SetStatus(a, "Transport: " + r);
                else if (same) SetStatus(a, "Transport: picks up anywhere again");
                else SetStatus(a, TextFormat("Transport: picks up only at this %s (%s job)", BuildingLabel(a.game.buildings[ob].type), JOB_NAME[u.mode]));
                a.unsaved = true;
            } else SetStatus(a, "Transports drive on their own. Right-click a facility to make one pick up only there.");
        }
    }

    if (!a.playing || a.mode != VIEW_SURFACE) a.tool = a.playing ? a.tool : TOOL_SELECT;
    bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT), held = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    if (!onTile) {
        if (click && inView && a.tool == TOOL_SELECT) { a.selX = a.selY = a.selZ = -1; a.selUnit = a.selBld = -1; a.selSite = -1; }
        return;
    }
    switch (a.tool) {
        case TOOL_SELECT:
            if (!click) break;
            a.selX = tx; a.selY = ty;
            a.selZ = a.mode == VIEW_SURFACE ? m.Top(tx, ty) - 1 : a.layer;
            a.selUnit = -1;
            if (a.playing) {  // nearest unit drawn under the mouse
                Vector2 wm = GetScreenToWorld2D(mouse, a.cam);
                float best = R * 1.1f;
                for (size_t ui = 0; ui < a.game.units.size(); ui++) {
                    if (!a.game.units[ui].alive) continue;
                    Vector2 p = UnitPos(a, a.game.units[ui]);
                    p.y -= R * 0.4f;
                    float d = std::hypot(wm.x - p.x, wm.y - p.y);
                    if (d < best) { best = d; a.selUnit = (int)ui; }
                }
            }
            a.selBld = a.playing && a.selUnit < 0 ? a.game.occ[(size_t)ty * m.W + tx] : -1;
            a.selSite = a.playing && a.selUnit < 0 && a.selBld < 0 && a.game.siteMask[(size_t)ty * m.W + tx] ? ty * m.W + tx : -1;
            break;
        case TOOL_ROAD:
            if (held && a.game.CanPlaceRoad(tx, ty).empty()) { a.game.StartRoad(tx, ty); a.unsaved = true; }
            else if (click) SetStatus(a, a.game.CanPlaceRoad(tx, ty));
            break;
        case TOOL_PIPE:
            if (held && a.game.CanPlacePipe(tx, ty).empty()) { a.game.StartPipe(tx, ty); a.unsaved = true; }
            else if (click) SetStatus(a, "Pipeline: " + a.game.CanPlacePipe(tx, ty));
            break;
        case TOOL_BULLDOZE:
            if ((click || (held && !a.game.occ.empty() && a.game.occ[(size_t)ty * m.W + tx] < 0 && !(a.game.siteMask[(size_t)ty * m.W + tx] & SM_BUILDING))) && a.game.Bulldoze(tx, ty)) { a.cacheDirty = true; a.unsaved = true; }
            break;
        case TOOL_PROCESSOR:
        case TOOL_WAREHOUSE:
        case TOOL_PUMP:
        case TOOL_TANK:
        case TOOL_GREENHOUSE:
        case TOOL_FOODSTORE:
        case TOOL_QUARTERS:
        case TOOL_UNIVERSITY:
        case TOOL_BOILER:
        case TOOL_SOLAR: case TOOL_BATTERY: case TOOL_COMBUSTION: case TOOL_WIND:
        case TOOL_FISSION: case TOOL_FUSION: case TOOL_LAUNCHER: case TOOL_CONVERTER:
        case TOOL_DEPOT: case TOOL_FABSHOP: case TOOL_MECHSHOP: case TOOL_ELECSHOP: case TOOL_ASSEMBLY:
        case TOOL_INTAKE: case TOOL_ICEDRILL: {
            if (!click) break;
            int type = ToolBuilding(a.tool);
            int ax, ay;
            Game::AnchorFor(type, tx, ty, ax, ay);
            if (a.game.setup) {  // the starting kit: free, built at once
                std::string w2 = a.game.PlaceKit(ax, ay, a.placeRot);
                if (!w2.empty()) SetStatus(a, std::string(BSPEC[type].name) + ": " + w2);
                else { a.tool = KitTool(a.game); a.cacheDirty = true; a.unsaved = true; }
                break;
            }
            int lvl = ToolLevel(a, a.tool);
            std::string why = a.game.StartBuilding(type, ax, ay, a.placeRot, lvl);
            if (why.empty()) {
                a.unsaved = true;
                SetStatus(a, TextFormat("%s: construction started (%.0f s of work)", BSPEC[type].name, a.game.BuildTime(type, lvl)));
            } else SetStatus(a, std::string(BSPEC[type].name) + ": " + why);
            break;
        }
        case TOOL_HARVESTER:
        case TOOL_TRANSPORT:
        case TOOL_GRADER: {
            if (!click) break;
            int type = ToolUnit(a.tool);
            if (!a.game.setup) { a.tool = TOOL_SELECT; a.tab = TAB_VEHICLES; SetStatus(a, "Vehicles are made by assembly plants: order them in the Vehicles tab"); break; }
            std::string why = a.game.PlaceKit(tx, ty, 0);
            if (why.empty()) { a.tool = KitTool(a.game); a.cacheDirty = true; a.unsaved = true; }
            else SetStatus(a, std::string(UNIT_NAME[type]) + ": " + why);
            break;
        }
    }
}

// ------------------------------------------------------------ research window
static Rectangle TechRect() {
    float m = 14;
    return Rectangle{m, TOP_H + 8.0f, GetScreenWidth() - 2 * m, GetScreenHeight() - TOP_H - 8.0f - m};
}
// The technology tree: a canvas that scrolls both ways (wheel, Shift+wheel, or drag). Row headers stay on
// the left and the level band stays on top. Lines show what each technology needs.
static Vector2 gTechScroll = {0, 0};
struct TechGroup { const char* name; Color col; std::vector<int> rows; };
static const std::vector<TechGroup>& TechGroups() {
    static const std::vector<TechGroup> G = {
        {"MINING AND STORAGE", Rgb(200, 170, 110), {B_PROCESSOR, B_WAREHOUSE, TechRow(TK_BUILDING, B_DEPOT)}},
        {"INDUSTRY", Rgb(230, 140, 90), {TechRow(TK_BUILDING, B_FABSHOP), TechRow(TK_BUILDING, B_MECHSHOP), TechRow(TK_BUILDING, B_ELECSHOP), TechRow(TK_BUILDING, B_ASSEMBLY)}},
        {"WATER", Rgb(110, 170, 240), {B_PUMP, B_TANK, B_BOILER}},
        {"FOOD AND PEOPLE", Rgb(130, 210, 120), {B_GREENHOUSE, B_FOODSTORE, B_QUARTERS, B_UNIVERSITY}},
        {"VEHICLES", Rgb(190, 150, 230), {TechRow(TK_UNIT, U_HARVESTER), TechRow(TK_UNIT, U_TRANSPORT), TechRow(TK_UNIT, U_GRADER)}},
    };
    return G;
}
static int RowIcon(int r) {
    static const int IC[TECH_ROWS] = {IC_PROCESSOR, IC_WAREHOUSE, IC_PUMP, IC_TANK, IC_GREENHOUSE, IC_FOODSTORE, IC_QUARTERS, IC_UNIVERSITY, IC_BOILER,
                                      IC_HARVESTER, IC_TRANSPORT, IC_GRADER, IC_DEPOT, IC_FABSHOP, IC_MECHSHOP, IC_ELECSHOP, IC_ASSEMBLY};
    return IC[r];
}
static void DrawIconTint(const App& a, int icon, Rectangle r, Color tint) {
    if (!a.iconsReady || icon < 0) return;
    const Texture2D& t = a.icons[icon].texture;
    DrawTexturePro(t, Rectangle{0, 0, (float)t.width, -(float)t.height}, r, Vector2{0, 0}, 0, tint);
}
static void Arrow(Vector2 tip, float size, Color c) {  // pointing right
    DrawTriangle(tip, Vector2{tip.x - size, tip.y - size * 0.6f}, Vector2{tip.x - size, tip.y + size * 0.6f}, c);
}
static void LevelPic(const App& a, int r, int l, Rectangle rc, Color tint) {
    int k = r * (MAX_LEVEL - 1) + l - 2;
    if (l >= 2 && k < a.levelIconsDone && a.levelIcons[r][l].id) {
        const Texture2D& t = a.levelIcons[r][l].texture;
        DrawTexturePro(t, Rectangle{0, 0, (float)t.width, -(float)t.height}, rc, Vector2{0, 0}, 0, tint);
    } else DrawIconTint(a, RowIcon(r), rc, tint);
}
static void DrawTechWindow(App& a) {
    Game& g = a.game;
    BuildLevelIcons(a, 12);
    Rectangle W = TechRect();
    gInModal = true;
    float& sx = gTechScroll.x; float& sy = gTechScroll.y;  // scroll, in pixels
    static Vector2 dragFrom = {-1, -1};    // left-drag panning
    static bool dragging = false;
    DrawRectangleRounded(W, 0.01f, 8, Rgb(20, 23, 32, 252));
    DrawRectangleRoundedLinesEx(W, 0.01f, 8, 1, Rgb(110, 130, 180));
    int x = (int)W.x + 18, y = (int)W.y + 12;
    TitleTxt("TECHNOLOGY TREE", x, y, 22, UI_ACCENT);
    if (Button(Rectangle{W.x + W.width - 104, W.y + 12, 88, 28}, "Close (K)", false, true, 14)) a.showTech = false;
    int unis = 0, working = 0;
    for (size_t i = 0; i < g.buildings.size(); i++)
        if (g.buildings[i].alive && g.buildings[i].type == B_UNIVERSITY) { unis++; if (g.buildings[i].staffed && g.buildings[i].target >= 0) working++; }
    const char* sub = unis == 0 ? "Build a university (People tab, U) to make research points."
                    : working == 0 ? "No university is working: each needs 8 workers and a road to living quarters."
                    : TextFormat("%d of %d universities working: %.1f research points per second", working, unis, g.ResearchRate());
    Txt(sub, x + 250, y + 5, 15, unis && working ? Rgb(150, 200, 255) : Rgb(250, 150, 100));
    int doneN = 0; for (int t = 0; t < TECH_COUNT; t++) doneN += g.Researched(t);
    const char* cnt = TextFormat("%d / %d researched", doneN, TECH_COUNT);
    Txt(cnt, (int)(W.x + W.width - 120 - Measure(cnt, 14)), y + 6, 14, UI_DIM);
    y += 34;
    // legend
    {
        int lx = x;
        auto sw = [&](Color fill, Color line, const char* t) {
            DrawRectangleRounded(Rectangle{(float)lx, (float)y + 2, 22, 13}, 0.3f, 4, fill);
            DrawRectangleRoundedLinesEx(Rectangle{(float)lx, (float)y + 2, 22, 13}, 0.3f, 4, 1, line);
            Txt(t, lx + 28, y, 13, UI_DIM); lx += 34 + Measure(t, 13) + 14;
        };
        sw(Rgb(34, 70, 48), Rgb(110, 200, 130), "researched");
        sw(Rgb(36, 62, 108), Rgb(110, 170, 235), "in progress");
        sw(Rgb(44, 49, 66), Rgb(120, 130, 160), "can start");
        sw(Rgb(30, 32, 42), Rgb(52, 55, 68), "locked");
        DrawCircle(lx + 8, y + 8, 7, Rgb(250, 200, 80)); Txt("unlocks a building", lx + 20, y, 13, UI_DIM); lx += 20 + Measure("unlocks a building", 13) + 18;
        DrawLineEx(Vector2{(float)lx, (float)y + 8}, Vector2{(float)lx + 26, (float)y + 8}, 2, Rgb(90, 180, 110)); Txt("needs (met)", lx + 32, y, 13, UI_DIM); lx += 40 + Measure("needs (met)", 13) + 14;
        DrawLineEx(Vector2{(float)lx, (float)y + 8}, Vector2{(float)lx + 26, (float)y + 8}, 2, Rgb(150, 110, 90)); Txt("needs (not yet)", lx + 32, y, 13, UI_DIM); lx += 40 + Measure("needs (not yet)", 13) + 14;
        Txt("Click a technology to research it.  Wheel / Shift+wheel or drag to scroll.", lx + 6, y, 13, UI_DIM);
    }
    y += 24;
    // geometry (content coordinates)
    Rectangle C = {W.x + 8, (float)y, W.width - 16, W.y + W.height - 8 - y};
    const float LEFT = 250, TOPB = 30, COLW = 236, NODEW = 168, NODEH = 84, ROWH = 100, GROUPH = 30;
    const auto& groups = TechGroups();
    float rowY[TECH_ROWS] = {};
    float contentH = TOPB;
    for (const TechGroup& gr : groups) { contentH += GROUPH; for (int r : gr.rows) { rowY[r] = contentH; contentH += ROWH; } }
    contentH += 12;
    float contentW = LEFT + (MAX_LEVEL - 1) * COLW + 20;
    float maxX = std::max(0.0f, contentW - C.width), maxY = std::max(0.0f, contentH - C.height);
    // input: wheel, Shift+wheel, horizontal wheel, drag
    Vector2 mp = GetMousePosition();
    bool inC = CheckCollisionPointRec(mp, C);
    if (inC) {
        Vector2 wv = GetMouseWheelMoveV();
        bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        if (shift) sx -= (wv.y + wv.x) * 90; else { sy -= wv.y * 90; sx -= wv.x * 90; }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) { dragFrom = mp; dragging = false; }
    }
    bool anyDown = IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE);
    if (dragFrom.x >= 0 && anyDown) {
        Vector2 d = GetMouseDelta();
        if (std::fabs(mp.x - dragFrom.x) + std::fabs(mp.y - dragFrom.y) > 6) dragging = true;
        if (dragging) { sx -= d.x; sy -= d.y; }
    }
    bool clickReleased = false;
    if (dragFrom.x >= 0 && !anyDown) { clickReleased = !dragging && IsMouseButtonReleased(MOUSE_BUTTON_LEFT); dragFrom = {-1, -1}; dragging = false; }
    sx = std::clamp(sx, 0.0f, maxX); sy = std::clamp(sy, 0.0f, maxY);
    auto NX = [&](int l) { return C.x + LEFT + (l - 2) * COLW + (COLW - NODEW) / 2 - sx; };
    auto NY = [&](int r) { return C.y + rowY[r] + (ROWH - NODEH) / 2 - sy; };
    Rectangle body = {C.x + LEFT, C.y + TOPB, C.width - LEFT, C.height - TOPB};  // nodes and links
    bool inBody = CheckCollisionPointRec(mp, body);
    // hovered technology
    int hoverT = -1;
    if (inBody && !dragging)
        for (int r = 0; r < TECH_ROWS && hoverT < 0; r++)
            for (int l = 2; l <= MAX_LEVEL; l++)
                if (CheckCollisionPointRec(mp, Rectangle{NX(l), NY(r), NODEW, NODEH})) { hoverT = TechIndex(r, l); break; }
    // background: column stripes and group bands
    BeginScissorMode((int)C.x, (int)C.y, (int)C.width, (int)C.height);
    DrawRectangleRec(C, Rgb(16, 18, 26));
    for (int l = 2; l <= MAX_LEVEL; l++)
        if (l % 2 == 0) DrawRectangle((int)(C.x + LEFT + (l - 2) * COLW - sx), (int)C.y, (int)COLW, (int)C.height, Rgb(255, 255, 255, 6));
    {
        float gy = TOPB;
        for (const TechGroup& gr : groups) {
            float yy = C.y + gy - sy;
            DrawRectangleGradientH((int)C.x, (int)yy, (int)C.width, (int)GROUPH, Fade(gr.col, 0.22f), Fade(gr.col, 0.0f));
            DrawRectangle((int)C.x, (int)yy + (int)GROUPH - 1, (int)C.width, 1, Fade(gr.col, 0.35f));
            gy += GROUPH + gr.rows.size() * ROWH;
        }
    }
    EndScissorMode();
    // links, then nodes (clipped to the body)
    BeginScissorMode((int)body.x, (int)body.y, (int)body.width, (int)body.height);
    auto linkCol = [&](int from, int to, bool cross) {
        bool hot = hoverT >= 0 && (hoverT == from || hoverT == to);
        Color c = g.Researched(from) ? Rgb(90, 180, 110, cross ? 190 : 220) : Rgb(150, 110, 90, cross ? 150 : 170);
        if (hot) c = g.Researched(from) ? Rgb(140, 240, 160) : Rgb(255, 170, 110);
        return std::pair<Color, float>(c, hot ? 3.5f : (cross ? 1.6f : 2.2f));
    };
    for (int pass = 0; pass < 2; pass++)   // hot links on top
    for (int r = 0; r < TECH_ROWS; r++)
        for (int l = 2; l <= MAX_LEVEL; l++) {
            int t = TechIndex(r, l);
            const TechSpec& T = TECH[t];
            for (int k = 0; k < 3; k++) {
                int p = T.pre[k];
                if (p < 0) continue;
                auto [c, th] = linkCol(p, t, k >= 1);
                bool hot = th > 3;
                if ((pass == 1) != hot) continue;
                int pr = p / (MAX_LEVEL - 1), pl = TECH[p].level;
                Vector2 s = {NX(pl) + NODEW, NY(pr) + NODEH / 2 + (k == 1 ? 10.0f : k == 2 ? -12.0f : 0.0f)};
                Vector2 e = {NX(l) - 2, NY(r) + NODEH / 2 + (k == 1 ? 14.0f : k == 2 ? -16.0f : 0.0f)};
                if (k == 0) DrawLineEx(s, Vector2{e.x - 6, e.y}, th, c);
                else {  // an S curve through its own lane in the gap, so crossing links don't pile up
                    float gap = e.x - s.x, lane = s.x + gap * (0.25f + 0.5f * ((pr * 5 + r * 3) % 9) / 8.0f);
                    Vector2 c1 = {lane, s.y}, c2 = {lane, e.y}, prev = s;
                    for (int q = 1; q <= 24; q++) {
                        float u = q / 24.0f, v = 1 - u;
                        Vector2 en = {e.x - 6, e.y};
                        Vector2 p = {v * v * v * s.x + 3 * v * v * u * c1.x + 3 * v * u * u * c2.x + u * u * u * en.x,
                                     v * v * v * s.y + 3 * v * v * u * c1.y + 3 * v * u * u * c2.y + u * u * u * en.y};
                        DrawLineEx(prev, p, th, c); prev = p;
                    }
                    DrawCircleV(s, th + 1.5f, c);
                }
                Arrow(e, 8, c);
            }
        }
    for (int r = 0; r < TECH_ROWS; r++)
        for (int l = 2; l <= MAX_LEVEL; l++) {
            int t = TechIndex(r, l);
            const TechSpec& T = TECH[t];
            Rectangle n = {NX(l), NY(r), NODEW, NODEH};
            if (n.x > body.x + body.width || n.x + NODEW < body.x || n.y > body.y + body.height || n.y + NODEH < body.y) continue;
            bool done = g.Researched(t), active = g.research == t;
            bool avail = g.CanResearch(t).empty();
            bool hot = hoverT == t;
            Color bg = done ? Rgb(34, 70, 48) : active ? Rgb(36, 62, 108) : avail ? (hot ? Rgb(58, 66, 90) : Rgb(44, 49, 66)) : (hot ? Rgb(40, 42, 54) : Rgb(30, 32, 42));
            Color ln = done ? Rgb(110, 200, 130) : active ? Rgb(110, 170, 235) : avail ? Rgb(120, 130, 160) : Rgb(52, 55, 68);
            if (hot) DrawRectangleRounded(Rectangle{n.x - 3, n.y - 3, n.width + 6, n.height + 6}, 0.14f, 8, Fade(ln, 0.25f));
            DrawRectangleRounded(n, 0.12f, 8, bg);
            DrawRectangleRoundedLinesEx(n, 0.12f, 8, active || hot ? 2.0f : 1.0f, ln);
            // picture: the building or vehicle, with its level
            Rectangle pic = {n.x + 5, n.y + 6, 60, 60};
            DrawRectangleRounded(pic, 0.2f, 6, Rgb(0, 0, 0, 70));
            LevelPic(a, r, l, pic, done || avail || active ? WHITE : Rgb(110, 112, 125));
            DrawCircle((int)(pic.x + 9), (int)(pic.y + pic.height - 6), 10, done ? Rgb(60, 150, 90) : Rgb(60, 66, 90));
            const char* lv = TextFormat("%d", l);
            Txt(lv, (int)(pic.x + 9 - Measure(lv, 11) / 2.0f), (int)(pic.y + pic.height - 13), 11, UI_TEXT);
            // name, field, cost or state
            int tx = (int)n.x + 70, tw = (int)NODEW - 74;
            std::string title = T.title;
            if (Measure(title.c_str(), 14) > tw) {  // two lines
                size_t sp = title.find(' ', title.size() / 2 - 2);
                if (sp == std::string::npos) sp = title.rfind(' ');
                if (sp != std::string::npos) {
                    Txt(Fit(title.substr(0, sp), tw, 13).c_str(), tx, (int)n.y + 5, 13, done || avail || active ? UI_TEXT : UI_DIM);
                    Txt(Fit(title.substr(sp + 1), tw, 13).c_str(), tx, (int)n.y + 21, 13, done || avail || active ? UI_TEXT : UI_DIM);
                } else Txt(Fit(title, tw, 13).c_str(), tx, (int)n.y + 5, 13, UI_TEXT);
            } else Txt(title.c_str(), tx, (int)n.y + 8, 14, done || avail || active ? UI_TEXT : UI_DIM);
            Txt(TextFormat("%s %d", T.field, l), tx, (int)n.y + 40, 11, Rgb(130, 136, 155));
            if (done) Txt("Researched", tx, (int)n.y + 58, 12, Rgb(130, 220, 140));
            else if (active && !g.researchWait.empty()) Txt("Paused", tx, (int)n.y + 58, 12, Rgb(240, 150, 90));
            else Txt(TextFormat("%d points", T.cost), tx, (int)n.y + 58, 12, avail || active ? UI_TEXT : UI_DIM);
            if (!done && (active || g.techPoints[t] > 0)) {
                DrawRectangle((int)n.x + 6, (int)(n.y + NODEH - 9), (int)(NODEW - 12), 4, Rgb(20, 24, 34));
                DrawRectangle((int)n.x + 6, (int)(n.y + NODEH - 9), (int)((NODEW - 12) * g.techPoints[t] / T.cost), 4, Rgb(110, 160, 240));
            }
            // a new building it unlocks: its picture in a gold ring
            int ub = 0, nu = 0;
            for (int bt = 0; bt < B_TYPE_COUNT; bt++)
                if (UnlockTech(bt) == t) {
                    Vector2 cc = {n.x + NODEW - 14 - 30.0f * ub, n.y - 4};
                    DrawCircleV(cc, 16, Rgb(250, 200, 80));
                    DrawCircleV(cc, 14, Rgb(30, 28, 20));
                    DrawIconTint(a, InfoFor(ToolForBuilding(bt)).icon, Rectangle{cc.x - 14, cc.y - 14, 28, 28}, WHITE);
                    ub++; nu++;
                }
            (void)nu;
            if (hot && avail && !active && clickReleased) { g.SetResearch(t); a.unsaved = true; }
        }
    EndScissorMode();
    // level band (sticky top)
    BeginScissorMode((int)body.x, (int)C.y, (int)body.width, (int)TOPB);
    DrawRectangle((int)body.x, (int)C.y, (int)body.width, (int)TOPB, Rgb(26, 29, 40));
    for (int l = 2; l <= MAX_LEVEL; l++) {
        const char* lt = TextFormat("LEVEL %d", l);
        float cx = C.x + LEFT + (l - 2) * COLW + COLW / 2 - sx;
        Txt(lt, (int)(cx - Measure(lt, 13) / 2.0f), (int)C.y + 7, 13, l == 3 || l == 6 || l == 9 ? Rgb(230, 190, 120) : UI_TEXT);
    }
    DrawRectangle((int)body.x, (int)(C.y + TOPB - 1), (int)body.width, 1, UI_LINE);
    EndScissorMode();
    // row headers (sticky left)
    BeginScissorMode((int)C.x, (int)body.y, (int)LEFT, (int)body.height);
    DrawRectangle((int)C.x, (int)body.y, (int)LEFT, (int)body.height, Rgb(24, 27, 37));
    Rectangle saveClip = gClip;
    gClip = Rectangle{C.x, body.y, LEFT, body.height};
    {
        float gy = TOPB;
        for (const TechGroup& gr : groups) {
            float yy = C.y + gy - sy;
            DrawRectangleGradientH((int)C.x, (int)yy, (int)LEFT, (int)GROUPH, Fade(gr.col, 0.30f), Fade(gr.col, 0.08f));
            TitleTxt(gr.name, (int)C.x + 10, (int)yy + 7, 14, gr.col);
            gy += GROUPH + gr.rows.size() * ROWH;
        }
    }
    for (int r = 0; r < TECH_ROWS; r++) {
        int t2 = TechIndex(r, 2);
        int kind = TECH[t2].kind, type = TECH[t2].type;
        float ry = C.y + rowY[r] - sy;
        if (ry > body.y + body.height || ry + ROWH < body.y) continue;
        DrawRectangle((int)C.x, (int)ry + (int)ROWH - 1, (int)LEFT, 1, Rgb(40, 44, 58));
        Rectangle pic = {C.x + 8, ry + 10, 78, 78};
        DrawRectangleRounded(pic, 0.15f, 6, Rgb(0, 0, 0, 80));
        LevelPic(a, r, g.MaxLevel(kind, type), pic, WHITE);  // as it looks at the best level researched
        int hx = (int)C.x + 94;
        Txt(kind != TK_BUILDING ? UNIT_NAME[type] : type == B_PUMP ? "Pump + intake" : type == B_BOILER ? "Boiler + ice drill" : BuildingLabel(type), hx, (int)ry + 10, 15, UI_TEXT);
        Txt(TECH[t2].field, hx, (int)ry + 30, 12, Rgb(150, 200, 255));
        int have = 0, lo = MAX_LEVEL, hi = 0;
        auto count = [&](int l) { have++; lo = std::min(lo, l); hi = std::max(hi, l); };
        if (kind == TK_BUILDING) { for (const Building& b : g.buildings) if (b.alive && TechType(b.type) == type) count(b.level); }
        else for (const Unit& u : g.units) if (u.alive && u.type == type) count(u.level);
        const char* sub2 = !have ? "none built" : lo == hi ? TextFormat("%d built, all L%d", have, lo) : TextFormat("%d built, L%d to L%d", have, lo, hi);
        Txt(sub2, hx, (int)ry + 47, 11, UI_DIM);
        bool any = false;
        if (kind == TK_BUILDING) { for (size_t i = 0; i < g.buildings.size(); i++) if (g.buildings[i].alive && TechType(g.buildings[i].type) == type && g.CanUpgrade(kind, (int)i).empty()) any = true; }
        else for (size_t i = 0; i < g.units.size(); i++) if (g.units[i].alive && g.units[i].type == type && g.CanUpgrade(kind, (int)i).empty()) any = true;
        if (Button(Rectangle{(float)hx, ry + 66, LEFT - 104, 24}, "Upgrade all", false, any, 13)) {
            int nUp = g.UpgradeAll(kind, type);
            SetStatus(a, TextFormat("Upgraded %d %s", nUp, kind != TK_BUILDING ? UNIT_NAME[type] : type == B_PUMP ? "pumps and intakes" : type == B_BOILER ? "boilers and ice drills" : BuildingLabel(type)));
            a.unsaved = true;
        }
    }
    gClip = saveClip;
    EndScissorMode();
    DrawRectangle((int)(C.x + LEFT - 1), (int)C.y, 1, (int)C.height, UI_LINE);
    DrawRectangle((int)C.x, (int)C.y, (int)LEFT, (int)TOPB, Rgb(26, 29, 40));
    Txt("FIELD", (int)C.x + 10, (int)C.y + 7, 13, UI_DIM);
    // scroll bars
    if (maxX > 0) {
        float bw = body.width * body.width / (contentW - LEFT);
        float bx = body.x + (body.width - bw) * sx / maxX;
        DrawRectangleRounded(Rectangle{bx, C.y + C.height - 7, bw, 5}, 1, 4, Rgb(120, 130, 160, 160));
    }
    if (maxY > 0) {
        float bh = body.height * body.height / (contentH - TOPB);
        float by = body.y + (body.height - bh) * sy / maxY;
        DrawRectangleRounded(Rectangle{C.x + C.width - 7, by, 5, bh}, 1, 4, Rgb(120, 130, 160, 160));
    }
    if (hoverT >= 0) {  // details of the technology under the mouse
        const TechSpec& T = TECH[hoverT];
        std::vector<std::pair<std::string, Color>> L;
        L.push_back({T.title, UI_ACCENT});
        L.push_back({TextFormat("%s, level %d", T.field, T.level), Rgb(170, 175, 190)});
        L.push_back({T.effect, Rgb(150, 200, 255)});
        L.push_back({TextFormat("%d research points, uses %s", T.cost, CostText(T.mat).c_str()), UI_TEXT});
        for (int k = 0; k < 3; k++)
            if (T.pre[k] >= 0) L.push_back({std::string("Needs ") + TECH[T.pre[k]].name, g.Researched(T.pre[k]) ? Rgb(130, 220, 140) : Rgb(240, 150, 110)});
        if (g.Researched(hoverT)) L.push_back({"Researched", Rgb(130, 220, 140)});
        else {
            std::string why = g.CanResearch(hoverT);
            if (!why.empty() && why.rfind("Needs ", 0) != 0) L.push_back({why, Rgb(240, 150, 110)});
            else if (g.techPoints[hoverT] > 0) L.push_back({TextFormat("%d%% done", (int)(100 * g.techPoints[hoverT] / T.cost)), UI_TEXT});
        }
        for (int bt = 0; bt < B_TYPE_COUNT; bt++)
            if (UnlockTech(bt) == hoverT) L.push_back({std::string("Unlocks a new building: ") + BuildingLabel(bt), Rgb(250, 200, 80)});
        L.push_back({"New at this level: " + CostText(g.BuildCost(T.kind, T.type, T.level)), UI_DIM});
        L.push_back({"Upgrade from the level below: " + CostText(g.UpgradeCost(T.kind, T.type, T.level)), UI_DIM});
        int tw = 0;
        for (auto& l : L) tw = std::max(tw, Measure(l.first.c_str(), 13));
        float th = 18.0f * L.size() + 8;
        float tx = std::min(mp.x + 16, W.x + W.width - tw - 24), ty = mp.y + 20;
        if (ty + th > W.y + W.height) ty = mp.y - th - 8;
        DrawRectangleRounded(Rectangle{tx, ty, (float)tw + 16, th}, 0.08f, 6, Rgb(10, 12, 18, 245));
        DrawRectangleRoundedLinesEx(Rectangle{tx, ty, (float)tw + 16, th}, 0.08f, 6, 1, UI_LINE);
        for (size_t k = 0; k < L.size(); k++) Txt(L[k].first.c_str(), (int)tx + 8, (int)(ty + 5 + 18 * k), 13, L[k].second);
    }
    gInModal = false;
}

// Backdrop behind the map: a hazy sky on planets, stars elsewhere
static void DrawSky(const App& a, Rectangle view) {
    bool planet = a.map.body == BODY_PLANET;
    // planets: a murky yellow-green haze, an atmosphere nobody can breathe
    Color top = planet ? Rgb(66, 62, 34) : Rgb(6, 7, 12), bottom = planet ? Rgb(20, 22, 16) : Rgb(14, 15, 22);
    DrawRectangleGradientV((int)view.x, (int)view.y, (int)view.width, (int)view.height, top, bottom);
    int n = planet ? 40 : 220;
    for (int i = 0; i < n; i++) {
        float sx = view.x + THash(i, 1, 901) * view.width, sy = view.y + THash(i, 2, 902) * view.height;
        float b = THash(i, 3, 903);
        float tw = 0.75f + 0.25f * std::sin((float)GetTime() * (0.5f + b * 2) + i);
        int al = (int)((planet ? 60 : 200) * b * tw);
        DrawRectangle((int)sx, (int)sy, b > 0.9f ? 2 : 1, b > 0.9f ? 2 : 1, Rgb(220, 225, 255, al));
    }
}
// Planets: slow drifting clouds of toxic haze over the map (screen space, very faint)
static void DrawHaze(const App& a, Rectangle view) {
    if (a.map.body != BODY_PLANET) return;
    float t = (float)GetTime();
    for (int i = 0; i < 7; i++) {
        float sp = 6 + THash(i, 4, 911) * 10;
        float x = view.x + std::fmod(THash(i, 1, 912) * (view.width + 600) + t * sp, view.width + 600) - 300;
        float y = view.y + THash(i, 2, 913) * view.height;
        float r = 180 + THash(i, 3, 914) * 220;
        DrawCircleGradient((int)x, (int)y, r, Rgb(170, 176, 80, 26), Rgb(170, 176, 80, 0));
    }
}
static void DrawView(App& a) {
    BuildIcons(a);
    SetView(a);
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    Rectangle view = ViewRect();
    ClearBackground(Rgb(10, 11, 16));
    BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
    DrawSky(a, view);
    BeginMode2D(a.cam);
    DrawMap(a, view);
    if (a.playing && a.mode == VIEW_SURFACE) DrawObjects(a, view);
    DrawBrush(a);
    EndMode2D();
    if (a.mode == VIEW_SURFACE) DrawHaze(a, view);
    if (a.playing && a.mode == VIEW_SURFACE) DrawObjectLabels(a);
    EndScissorMode();

    // hover tooltip-free hint line
    const char* help = a.playing
        ? "Right-drag/WASD: move   Wheel: zoom   Q/E: rotate   Right-click: dig / grade / prefer processor / transport pickup   P: pipes over roads   N: labels   R: turn building   , .: build level   K: research   Space: pause   T: speed   Del: remove unit   Esc: cancel"
        : "WASD/arrows or right-drag: move   Wheel: zoom   Q/E: rotate (R resets)   C: recenter   L: surface/layers   [ ]: layer down/up   O: overlay   H: height colours   G: grid";
    int vx = (int)view.x, vr = (int)(view.x + view.width);
    DrawRectangle(vx, sh - 24, (int)view.width, 24, Rgb(0, 0, 0, 150));
    Txt(Fit(help, (int)view.width - 12, 14).c_str(), vx + 8, sh - 19, 14, UI_DIM);
    int statusY = sh - 58;
    if (a.hovX >= 0 && a.mode == VIEW_SURFACE) {  // height of the tile under the mouse
        int top = a.map.Top(a.hovX, a.hovY), g = a.map.GroundHeight(a.hovX, a.hovY);
        std::string t = TextFormat("Height %d", g);
        if (top > g) t += TextFormat("  (water %d deep)", top - g);
        Vector2 mp = GetMousePosition();
        int tw = Measure(t.c_str(), 14);
        float lx = std::min(mp.x + 18, (float)(vr - tw - 14)), ly = mp.y + 20;
        DrawRectangleRounded(Rectangle{lx, ly, (float)tw + 12, 22}, 0.5f, 6, Rgb(10, 12, 18, 200));
        Txt(t.c_str(), (int)lx + 6, (int)ly + 2, 14, a.heightCol && top == g ? HeightColor(a.map, g - 1) : UI_TEXT);
    }
    if (a.playing) {  // time controls
        // time controls at the top right of the map
        float sx = vr - 10 - (36 + 3 * 34 + 12);
        if (Button(Rectangle{sx, (float)TOP_H + 36, 36, 26}, a.paused ? ">" : "||", a.paused, true, 14)) a.paused = !a.paused;
        sx += 40;
        for (int sp : {1, 2, 4}) {
            if (Button(Rectangle{sx, (float)TOP_H + 36, 32, 26}, TextFormat("%dx", sp), a.speed == sp && !a.paused, true, 13)) { a.speed = sp; a.paused = false; }
            sx += 34;
        }
        int secs = (int)a.game.time;
        const char* clock = TextFormat("%s  %02d:%02d:%02d", a.paused ? "PAUSED" : TextFormat("%dx", a.speed), secs / 3600, secs / 60 % 60, secs % 60);
        Txt(clock, vr - Measure(clock, 18) - 10, TOP_H + 10, 18, a.paused ? Rgb(240, 110, 90) : UI_TEXT);
        const char* ppl = TextFormat("People %d / %d   Jobs %d / %d", a.game.Population(), a.game.Housing(), a.game.Employed(), a.game.WorkersNeeded());
        bool short_ = a.game.Employed() < a.game.WorkersNeeded() || a.game.homeless > 0;
        Txt(ppl, vr - Measure(ppl, 15) - 10, TOP_H + 68, 15, short_ ? Rgb(250, 150, 100) : Rgb(220, 200, 250));
        {
            const Game& g = a.game;
            bool shortP = g.powerUsed + 0.5f < g.powerDemand;
            const char* pw = TextFormat("Power %.0f / %.0f kW  %s", g.powerUsed, g.powerDemand, g.Sun() > 0 ? "day" : "night");
            Txt(pw, vr - Measure(pw, 15) - 10, TOP_H + 88, 15, shortP ? Rgb(250, 120, 100) : Rgb(240, 210, 90));
            const char* vpT = TextFormat("Victory %.0f / %d", g.vp, g.vpTarget);
            Txt(vpT, vr - Measure(vpT, 15) - 10, TOP_H + 108, 15, g.won ? Rgb(250, 210, 90) : UI_TEXT);
        }
        if (a.game.won && !a.seenWon) { a.seenWon = true; a.wonAt = GetTime(); }
        if (GetTime() - a.wonAt < 8) {
            const char* msg = TextFormat("VICTORY! %d points reached. The colony goes on.", a.game.vpTarget);
            int tw = Measure(msg, 26);
            DrawRectangleRounded(Rectangle{(float)(vx + view.width / 2 - tw / 2 - 20), (float)TOP_H + 150, (float)tw + 40, 48}, 0.4f, 8, Rgb(40, 30, 6, 230));
            Txt(msg, (int)(vx + view.width / 2 - tw / 2), TOP_H + 161, 26, Rgb(255, 215, 90));
        }
        if (a.game.setup) {
            const char* msg = a.game.kitStep < a.game.KitCount()
                ? TextFormat("Landing: place the %s (%d of %d)", KIT[a.game.kitStep].kind == TK_BUILDING ? BSPEC[KIT[a.game.kitStep].type].name : UNIT_NAME[KIT[a.game.kitStep].type], a.game.kitStep + 1, a.game.KitCount())
                : "Everything is placed: press \"Land the colony\" to start";
            int tw = Measure(msg, 20);
            DrawRectangleRounded(Rectangle{(float)(vx + view.width / 2 - tw / 2 - 14), (float)TOP_H + 100, (float)tw + 28, 34}, 0.4f, 8, Rgb(10, 12, 18, 210));
            Txt(msg, (int)(vx + view.width / 2 - tw / 2), TOP_H + 106, 20, UI_ACCENT);
        }
    }
    if (GetTime() < a.statusUntil && !a.status.empty()) {
        int tw = Measure(a.status.c_str(), 18);
        DrawRectangle(vx + 8, statusY, tw + 16, 28, Rgb(0, 0, 0, 170));
        Txt(a.status.c_str(), vx + 16, statusY + 5, 18, UI_ACCENT);
    }
    int legendY = TOP_H + 8;
    if (a.overlay >= 0) {  // legend
        DrawRectangle(vx + 8, legendY, 230, 52, Rgb(0, 0, 0, 160));
        Txt(TextFormat("Overlay: %s", COMP_NAME[a.overlay]), vx + 16, legendY + 5, 16, COMP_COL[a.overlay]);
        for (int i = 0; i < 100; i++) DrawRectangle(vx + 16 + i * 2, legendY + 26, 2, 10, Mix(Rgb(22, 24, 32), COMP_COL[a.overlay], std::sqrt(i / 99.0f)));
        Txt("poor", vx + 16, legendY + 38, 10, UI_DIM);
        Txt("rich", vx + 200, legendY + 38, 10, UI_DIM);
        legendY += 60;
    }
    if (a.heightCol && a.mode == VIEW_SURFACE && a.overlay < 0) {  // height legend: one swatch per height
        const Map& m = a.map;
        int n = m.maxH - m.minH + 1, sw2 = std::max(3, std::min(12, 220 / std::max(1, n)));
        DrawRectangle(vx + 8, legendY, n * sw2 + 16, 52, Rgb(0, 0, 0, 160));
        Txt("Height colours", vx + 16, legendY + 5, 16, UI_TEXT);
        for (int h = m.minH; h <= m.maxH; h++) DrawRectangle(vx + 16 + (h - m.minH) * sw2, legendY + 26, sw2, 10, HeightColor(m, h - 1));
        Txt(TextFormat("%d", m.minH), vx + 16, legendY + 38, 10, UI_DIM);
        const char* hiS = TextFormat("%d", m.maxH);
        Txt(hiS, vx + 16 + n * sw2 - Measure(hiS, 10), legendY + 38, 10, UI_DIM);
    }
    if (a.showFps) Txt(TextFormat("%d FPS", GetFPS()), vr - 80, TOP_H + 8, 18, GREEN);

    // top bar
    DrawRectangle(0, 0, sw, TOP_H, UI_PANEL);
    DrawLine(0, TOP_H - 1, sw, TOP_H - 1, UI_LINE);
    float bx = 6;
    auto btn = [&](const char* label, float w, bool on = false, bool en = true) {
        bool r = Button(Rectangle{bx, 4, w, TOP_H - 8}, label, on, en, 16);
        bx += w + 6;
        return r;
    };
    if (btn("< Menu", 80)) { LeaveView(a); return; }
    if (btn("Surface", 84, a.mode == VIEW_SURFACE)) SetMode(a, VIEW_SURFACE);
    if (btn("Layers", 76, a.mode == VIEW_LAYER)) SetMode(a, VIEW_LAYER);
    if (btn("-", 30, false, true)) SetLayer(a, a.mode == VIEW_LAYER ? a.layer - 1 : a.layer);
    Txt(TextFormat("Layer %2d / %d", a.layer, a.map.D - 1), (int)bx + 2, 11, 16, a.mode == VIEW_LAYER ? UI_TEXT : UI_DIM);
    bx += 112;
    if (btn("+", 30, false, true)) SetLayer(a, a.mode == VIEW_LAYER ? a.layer + 1 : a.layer);
    bx += 6;
    if (btn("<", 28)) Rotate(a, -PI / 6);
    if (btn(">", 28)) Rotate(a, PI / 6);
    if (btn(a.overlay < 0 ? "Overlay: none" : TextFormat("Overlay: %s", COMP_NAME[a.overlay]), 180, a.overlay >= 0)) {
        a.overlay = a.overlay >= E_COUNT ? -1 : a.overlay + 1;
        a.cacheDirty = true;
    }
    if (btn("Heights", 76, a.heightCol)) { a.heightCol = !a.heightCol; a.cacheDirty = true; }
    if (btn("Grid", 54, a.grid)) a.grid = !a.grid;
    if (a.playing) {
        if (btn(a.unsaved ? "Save (F5) *" : "Save (F5)", 110)) SaveGame(a);
        if (btn("Research (K)", 120, a.showTech, !a.game.setup)) a.showTech = !a.showTech;
        if (btn("Pipes (P)", 90, a.showPipes)) a.showPipes = !a.showPipes;
        if (btn("Labels (N)", 100, a.showLabels)) a.showLabels = !a.showLabels;
    } else {
        if (btn("Start playing", 130)) a.askDifficulty = true;
    }
    if (a.showTech && (!a.playing || a.game.setup)) a.showTech = false;
    gModal = a.showTech ? TechRect() : Rectangle{0, 0, 0, 0};
    DrawSideMenu(a);
    DrawPanel(a);
    if (a.showTech) DrawTechWindow(a);
    gModal = Rectangle{0, 0, 0, 0};
    if (a.askDifficulty) {  // choose the difficulty, then the game starts on a copy
        DrawRectangle(0, 0, sw, sh, Rgb(0, 0, 0, 160));
        float bw2 = 560, bh = 400, bx2 = (sw - bw2) / 2, by2 = (sh - bh) / 2;
        DrawRectangleRounded(Rectangle{bx2, by2, bw2, bh}, 0.06f, 8, UI_PANEL);
        DrawRectangleRoundedLinesEx(Rectangle{bx2, by2, bw2, bh}, 0.06f, 8, 1, UI_LINE);
        TitleTxt("CHOOSE A DIFFICULTY", (int)bx2 + 24, (int)by2 + 20, 20, UI_ACCENT);
        Txt("Then place the first living quarters. Time starts when it lands.", (int)bx2 + 24, (int)by2 + 52, 15, UI_DIM);
        static const char* DESC[3] = {"Calm start, 30% more lander supplies", "Build water and food quickly", "Hardly any margin: plan before landing (a second transport comes in the kit)"};
        for (int d = 0; d < 3; d++) {
            Rectangle r = {bx2 + 24, by2 + 84 + d * 70, bw2 - 48, 60};
            if (Button(r, "", false, true, 16)) { a.askDifficulty = false; StartPlaying(a, d, a.vpChoice); }
            const DifficultySpec& D = DIFFICULTY[d];
            Txt(D.name, (int)r.x + 14, (int)r.y + 8, 20, d == 0 ? Rgb(130, 220, 130) : d == 1 ? Rgb(240, 200, 90) : Rgb(250, 120, 100));
            Txt(TextFormat("%d people, food and water for %d min", D.people, (int)D.minutes), (int)r.x + 110, (int)r.y + 8, 16, UI_TEXT);
            Txt(DESC[d], (int)r.x + 110, (int)r.y + 32, 14, UI_DIM);
        }
        {  // win condition: victory points (the game goes on after it)
            int vy = (int)by2 + 300;
            Txt("Victory points to win:", (int)bx2 + 24, vy + 5, 15, UI_TEXT);
            static const int VPS[4] = {100, 250, 500, 1000};
            for (int k = 0; k < 4; k++)
                if (Button(Rectangle{bx2 + 200 + k * 62, (float)vy, 56, 26}, TextFormat("%d", VPS[k]), a.vpChoice == VPS[k], true, 14)) a.vpChoice = VPS[k];
            Txt("Points: 10 per 100 people, and exports by space launcher. Play goes on after a win.", (int)bx2 + 24, vy + 32, 12, UI_DIM);
        }
        if (Button(Rectangle{bx2 + bw2 - 124, by2 + bh - 38, 100, 28}, "Cancel", false, true, 15)) a.askDifficulty = false;
    }
}

// ------------------------------------------------- showcase (development aid)
// colony --showcase <prefix>: builds a small flat colony with one of every building and
// vehicle, then saves screenshots from several view angles, with and without sprites.
static void Showcase(App& a, const char* prefix) {
    Map m;
    m.body = BODY_PLANET; m.W = 54; m.H = 34; m.D = 6; m.minH = 1; m.maxH = 6;
    m.vox.assign((size_t)m.W * m.H * m.D, Voxel());
    for (int y = 0; y < m.H; y++)
        for (int x = 0; x < m.W; x++)
            for (int z = 0; z <= 4; z++) {
                Voxel& v = m.At(x, y, z);
                v.mat = z == 0 ? M_BEDROCK : M_GROUND;
                v.units = ORE_UNITS;
            }
    m.RecomputeAllTops();
    m.name = "showcase";
    OpenMap(a, std::move(m), a.savesDir / "showcase.cpsave", true);
    Game& g = a.game;
    g.StartColony(1, 250);
    g.setup = false;
    const char* lv = std::getenv("COLONY_SHOWCASE_LEVEL");
    int level = lv ? std::atoi(lv) : 1;
    // every building type in rows of six, plus a second warehouse and tanks turned
    {
        int k = 0;
        for (int t = 0; t < B_TYPE_COUNT; t++, k++) {
            int bx = 3 + (k % 6) * 7, by = 3 + (k / 6) * 6;
            if (IsSmallSource(t)) { a.map.At(bx, by, a.map.Top(bx, by) - 1).mat = t == B_INTAKE ? M_WATER : M_ICE; a.map.revision++; }  // a 1-tile pocket under it
            g.AddBuilding(t, bx, by, 0, HasLevels(t) ? level : 1);
        }
        g.AddBuilding(B_WAREHOUSE, 45, 3, 1, level);
        g.AddBuilding(B_TANK, 47, 11, 2, level);
    }
    for (int x = 2; x < 52; x++) g.road[(size_t)30 * m.W + x] = 1;
    for (int k = 0; k < 9; k++) g.SpawnUnit(k % 3 == 0 ? U_TRANSPORT : k % 3 == 1 ? U_HARVESTER : U_GRADER, 4 + k * 5, 30, level);
    // a few vehicles at work, off the road, to show what they do
    for (Unit& u : g.units) {
        int k = u.id;
        if (k == 1 || k == 2) { u.y = 32; u.x = 4 + k * 5; }
        if (k == 1) { u.state = S_DIGGING; u.digX = u.x + 1; u.digY = u.y; u.ore.resize(3); }
        if (k == 2) { u.state = S_GRADING; u.gradeX = u.x + 1; u.gradeY = u.y; u.fill = 4; }
        if (k == 4 || k == 5) { u.y = 32; u.x = 4 + k * 5; u.path = {32 * a.map.W + u.x + 1}; u.pathPos = 0; u.stepT = 0.3f; }
        if (k == 4) u.ore.resize(5);
        if (k == 5) u.fill = 10;
        if (k == 7) { u.state = S_UNLOADING; u.ore.resize(4); u.bld = 0; }
    }
    a.paused = true;
    gFxDemo = true;
    gFxNight = std::getenv("COLONY_SHOWCASE_NIGHT") != nullptr;
    a.facing.assign(g.units.size(), 0.0f);
    for (size_t i = 0; i < a.facing.size(); i++) a.facing[i] = (float)i * 0.9f;
    a.cacheDirty = true;
    const int steps[] = {0, 1, 3, 8};
    for (int sp = 1; sp >= 0; sp--) {
        gUseSprites = sp == 1;
        for (int st : steps) {
            a.angle = 0;
            FitCamera(a);
            Rotate(a, st * PI / 6);
            a.showLabels = false;
            const int spots[][2] = {{12, 6}, {33, 6}, {12, 15}, {33, 15}, {12, 21}, {30, 24}, {24, 30}, {12, 31}, {33, 31}, {35, 21}};
            int n = 0;
            for (auto& sp2 : spots) {
                SetView(a);
                Rectangle v = ViewRect();
                a.cam.offset = Vector2{v.x + v.width / 2, v.y + v.height / 2};
                a.cam.target = TileTop(a, sp2[0], sp2[1]);
                a.cam.zoom = 1.6f;
                for (int f = 0; f < 3; f++) { BeginDrawing(); DrawView(a); EndDrawing(); }
                TakeScreenshot(TextFormat("%s_%s_%02d_%d.png", prefix, sp ? "sprites" : "classic", st, n++));
            }
        }
    }
    // the research screen, with what can be researched in a few passes done
    for (int pass = 0; pass < 3; pass++) {
        std::vector<int> ok;
        for (int t = 0; t < TECH_COUNT; t++) if (TECH[t].level <= 4 && g.CanResearch(t).empty()) ok.push_back(t);
        for (int t : ok) g.SetResearched(t);
    }
    a.showTech = true;
    for (int f = 0; f < 3; f++) { BeginDrawing(); DrawView(a); EndDrawing(); }
    TakeScreenshot(TextFormat("%s_research.png", prefix));
}

int main(int argc, char** argv) {
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "Colony Planner");
    SetWindowMinSize(1000, 640);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    rlDisableBackfaceCulling();
    BuildAtlas();

    App a;
    const char* appDir = GetApplicationDirectory();
    a.baseDir = fs::path(appDir && *appDir ? appDir : ".");
    a.mapsDir = a.baseDir / "maps";
    gFontDir = (a.baseDir / "assets" / "fonts").string() + "/";
    {
        std::string err;
        if (!SpritesLoad((a.baseDir / "assets" / "sprites").string() + "/", &err)) TraceLog(LOG_WARNING, "Sprites: %s", err.c_str());
        HotspotsLoad((a.baseDir / "assets" / "sprites" / "hotspots.txt").string());
    }
    a.savesDir = a.baseDir / "saves";
    std::error_code ec;
    fs::create_directories(a.mapsDir, ec);
    fs::create_directories(a.savesDir, ec);
    a.gp.body = BODY_PLANET;
    a.gp.w = a.gp.h = 120;
    a.seedText = std::to_string(RandomSeed());
    ScanFiles(a);
    if (argc >= 3 && std::strcmp(argv[1], "--showcase") == 0) {
        Showcase(a, argv[2]);
        SpritesUnload();
        CloseWindow();
        return 0;
    }

    while (!WindowShouldClose()) {
        if (a.screen == SCR_VIEW) UpdateView(a);
        BeginDrawing();
        if (a.screen == SCR_MENU) DrawMenu(a);
        else DrawView(a);
        if (a.genState == 1) {
            DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Rgb(0, 0, 0, 170));
            Txt("Generating map...", GetScreenWidth() / 2 - 110, GetScreenHeight() / 2 - 12, 26, UI_ACCENT);
        }
        EndDrawing();

        if (a.genState == 2) {
            Map m;
            double t0 = GetTime();
            GenerateMap(a.gp, m);
            std::string nm = a.nameText;
            while (!nm.empty() && (nm.back() == ' ' || nm.back() == '.')) nm.pop_back();
            while (!nm.empty() && nm.front() == ' ') nm.erase(nm.begin());
            if (!nm.empty()) m.name = nm;
            fs::path path = a.mapsDir / (m.name + ".cpmap");
            for (int k = 2; fs::exists(path); k++) {  // never overwrite another map
                m.name = (nm.empty() ? DefaultMapName(a.gp) : nm) + " (" + std::to_string(k) + ")";
                path = a.mapsDir / (m.name + ".cpmap");
            }
            a.nameText.clear();
            std::string err;
            bool ok = SaveMap(m, path.string(), &err);
            double t1 = GetTime();
            OpenMap(a, std::move(m), path, false);
            SetStatus(a, ok ? TextFormat("Generated and saved maps/%s in %.1f s", path.filename().string().c_str(), t1 - t0)
                            : "Generated, but saving failed: " + err);
            a.genState = 0;
        } else if (a.genState == 1) a.genState = 2;  // the overlay was drawn, generate next frame
    }
    if (a.screen == SCR_VIEW && a.playing && a.unsaved) SaveGame(a);
    SpritesUnload();
    CloseWindow();
    return 0;
}
