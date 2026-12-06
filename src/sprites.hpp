// Pre-rendered sprite library (assets/sprites): buildings and vehicles rendered offline
// from 3D models (see art/) and packed into DXT5 texture pages with mipmaps.
#pragma once
#include "raylib.h"
#include <string>

#include <vector>

struct SpriteFrame {
    int page = 0;
    Rectangle src{};      // pixels on the page
    float pivotX = 0, pivotY = 0;  // ground anchor inside the sprite, in pixels
};

// Loads assets/sprites/sprites.cpa and its pages. Returns false (and the game keeps
// drawing everything with triangles) if the files are missing or the GPU can't take them.
bool SpritesLoad(const std::string& dir, std::string* err = nullptr);
void SpritesUnload();
bool SpritesReady();
float SpritesPPU();  // sprite pixels per hex radius
// A sprite is one or more pieces (layers keep only the parts that change).
using SpriteSet = std::vector<SpriteFrame>;
// id: "<model>@<level>" (e.g. "warehouse@1") or "<model>@band", variant: centre-row parity
// for rectangles, frame: 0..frames-1. nullptr if the library has no such sprite.
const SpriteSet* SpriteFind(const std::string& id, int variant, int frame);
int SpriteFrames(const std::string& id);  // 0 if the id is unknown
// Draws the sprite with its pivot at world position p; scale = world units per sprite pixel.
void SpriteDraw(const SpriteSet& s, Vector2 p, float scale, Color tint);
