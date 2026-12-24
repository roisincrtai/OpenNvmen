#pragma once

#include "sprites.hpp"

namespace platformer {

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

Rect frameRect(const numen::render::Atlas &atlas, int index);
numen::procedural::Rgba pixel(const numen::render::Atlas &atlas, int x, int y);
void setPixel(numen::render::Atlas &atlas, int x, int y, numen::procedural::Rgba colour);
void fillAlpha(numen::render::Atlas &atlas, int x, int y, int width, int height, float alpha);
void blurFrame(numen::render::Atlas &atlas, int index, int radius);
void normals(numen::render::Atlas &atlas, const float *relief, int count, float detail);

}
