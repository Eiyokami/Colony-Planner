#include "sprites.hpp"
#include "rlgl.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <tuple>
#include <vector>

static bool PageReady(int p);

namespace {
struct Lib {
    float ppu = 32;
    std::string dir;
    std::vector<std::string> names;  // page files, loaded the first time a sprite on them is drawn
    std::vector<Texture2D> pages;
    std::vector<char> failed;
    std::map<std::tuple<std::string, int, int>, SpriteSet> frames;
    std::map<std::string, int> count;
    bool ready = false;
} L;

template <class T> bool Rd(FILE* f, T& v) { return std::fread(&v, sizeof v, 1, f) == 1; }
}  // namespace

bool SpritesReady() { return L.ready; }
float SpritesPPU() { return L.ppu; }

void SpritesUnload() {
    for (Texture2D& t : L.pages) if (t.id) UnloadTexture(t);
    L = Lib{};
}

bool SpritesLoad(const std::string& dir, std::string* err) {
    SpritesUnload();
    auto fail = [&](const char* why) { if (err) *err = why; SpritesUnload(); return false; };
    FILE* f = std::fopen((dir + "sprites.cpa").c_str(), "rb");
    if (!f) return fail("no sprite library");
    char magic[4];
    uint32_t ver = 0, np = 0, ne = 0;
    float ppu = 0;
    bool ok = std::fread(magic, 1, 4, f) == 4 && !std::memcmp(magic, "CPSA", 4) && Rd(f, ver) && ver == 2 && Rd(f, ppu) && Rd(f, np) && Rd(f, ne);
    std::vector<std::string> names;
    for (uint32_t i = 0; ok && i < np; i++) {
        uint16_t w, h, n;
        ok = Rd(f, w) && Rd(f, h) && Rd(f, n);
        std::string s(n, '\0');
        ok = ok && std::fread(&s[0], 1, n, f) == n;
        names.push_back(s);
    }
    for (uint32_t i = 0; ok && i < ne; i++) {
        uint8_t kl;
        ok = Rd(f, kl);
        std::string id(kl, '\0');
        ok = ok && std::fread(&id[0], 1, kl, f) == kl;
        uint8_t var, fr, nf;
        uint16_t pg, x, y, w, h;
        float px, py;
        ok = ok && Rd(f, var) && Rd(f, fr) && Rd(f, nf) && Rd(f, pg) && Rd(f, x) && Rd(f, y) && Rd(f, w) && Rd(f, h) && Rd(f, px) && Rd(f, py);
        if (!ok) break;
        SpriteFrame sf;
        sf.page = pg;
        sf.src = Rectangle{(float)x, (float)y, (float)w, (float)h};
        sf.pivotX = px;
        sf.pivotY = py;
        L.frames[{id, var, fr}].push_back(sf);
        L.count[id] = nf;
    }
    std::fclose(f);
    if (!ok) return fail("damaged sprite library");
    L.ppu = ppu;
    L.dir = dir;
    L.names = names;
    L.pages.assign(names.size(), Texture2D{});
    L.failed.assign(names.size(), 0);
    L.ready = true;
    return true;
}

// The pages are square DXT5 DDS files with every mip level down to 1x1. They are read here
// rather than by raylib's DDS loader, which guesses the size of the mip chain.
static Texture2D LoadDxt5(const char* path) {
    Texture2D t{};
    FILE* f = std::fopen(path, "rb");
    if (!f) return t;
    unsigned char hd[128];
    bool ok = std::fread(hd, 1, 128, f) == 128 && !std::memcmp(hd, "DDS ", 4) && !std::memcmp(hd + 84, "DXT5", 4);
    uint32_t h = 0, w = 0, mips = 1;
    if (ok) { std::memcpy(&h, hd + 12, 4); std::memcpy(&w, hd + 16, 4); std::memcpy(&mips, hd + 28, 4); }
    ok = ok && w == h && w >= 4 && w <= 4096 && mips >= 1 && mips <= 13;
    size_t size = 0;
    for (uint32_t k = 0, s = w; ok && k < mips; k++, s = s > 1 ? s / 2 : 1) size += (size_t)((s + 3) / 4) * ((s + 3) / 4) * 16;
    std::vector<unsigned char> data(size);
    ok = ok && std::fread(data.data(), 1, size, f) == size;
    std::fclose(f);
    if (!ok) return t;
    t.id = rlLoadTexture(data.data(), (int)w, (int)h, PIXELFORMAT_COMPRESSED_DXT5_RGBA, (int)mips);
    if (!t.id) return t;
    t.width = (int)w; t.height = (int)h; t.mipmaps = (int)mips; t.format = PIXELFORMAT_COMPRESSED_DXT5_RGBA;
    return t;
}

static bool PageReady(int p) {
    if (p < 0 || p >= (int)L.pages.size() || L.failed[p]) return false;
    if (L.pages[p].id) return true;
    Texture2D t = LoadDxt5((L.dir + L.names[p]).c_str());
    if (!t.id) {  // e.g. no DXT5 support: these sprites fall back to the classic drawing
        L.failed[p] = 1;
        TraceLog(LOG_WARNING, "Sprites: could not load %s", L.names[p].c_str());
        return false;
    }
    SetTextureFilter(t, t.mipmaps > 1 ? TEXTURE_FILTER_TRILINEAR : TEXTURE_FILTER_BILINEAR);
    SetTextureWrap(t, TEXTURE_WRAP_CLAMP);
    L.pages[p] = t;
    return true;
}

const SpriteSet* SpriteFind(const std::string& id, int variant, int frame) {
    if (!L.ready) return nullptr;
    auto it = L.frames.find({id, variant, frame});
    if (it == L.frames.end()) return nullptr;
    for (const SpriteFrame& f : it->second) if (!PageReady(f.page)) return nullptr;
    return &it->second;
}

int SpriteFrames(const std::string& id) {
    auto it = L.count.find(id);
    return it == L.count.end() ? 0 : it->second;
}

void SpriteDraw(const SpriteSet& s, Vector2 p, float scale, Color tint) {
    for (const SpriteFrame& f : s) {
        if (!PageReady(f.page)) continue;
        Rectangle dst{p.x - f.pivotX * scale, p.y - f.pivotY * scale, f.src.width * scale, f.src.height * scale};
        DrawTexturePro(L.pages[f.page], f.src, dst, Vector2{0, 0}, 0, tint);
    }
}
