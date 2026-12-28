#pragma once

#include "sprites.hpp"

namespace platformer {

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

Rect frameRect(const nvmen::render::Atlas &atlas, int index);
nvmen::procedural::Rgba pixel(const nvmen::render::Atlas &atlas, int x, int y);
void setPixel(nvmen::render::Atlas &atlas, int x, int y, nvmen::procedural::Rgba colour);
void fillAlpha(nvmen::render::Atlas &atlas, int x, int y, int width, int height, float alpha);
void blurFrame(nvmen::render::Atlas &atlas, int index, int radius);
void normals(nvmen::render::Atlas &atlas, const float *relief, int count, float detail);

}
