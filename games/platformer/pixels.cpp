#include "pixels.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

namespace platformer {

using numen::procedural::Rgba;
using numen::render::Atlas;

Rect frameRect(const Atlas &atlas, int index) {
    if (index < 0 || index >= atlas.frames()) return {};
    const numen::render::AtlasFrame &f = atlas.frame(index);
    return {f.x, f.y, f.width, f.height};
}

Rgba pixel(const Atlas &atlas, int x, int y) { return atlas.image().at(x, y); }

void setPixel(Atlas &atlas, int x, int y, Rgba colour) { atlas.image().set(x, y, colour); }

void fillAlpha(Atlas &atlas, int x, int y, int width, int height, float alpha) {
    for (int j = y; j < y + height; ++j)
        for (int i = x; i < x + width; ++i) atlas.image().set(i, j, {1, 1, 1, alpha});
}

namespace {

std::vector<float> boxBlur(const std::vector<float> &src, int w, int h, int r) {
    std::vector<float> tmp(src.size()), out(src.size());
    float span = static_cast<float>(2 * r + 1);
    for (int y = 0; y < h; ++y) {
        const float *row = &src[static_cast<std::size_t>(y * w)];
        float sum = 0;
        for (int k = -r; k <= r; ++k) sum += row[std::clamp(k, 0, w - 1)];
        for (int x = 0; x < w; ++x) {
            tmp[static_cast<std::size_t>(y * w + x)] = sum / span;
            sum += row[std::min(x + r + 1, w - 1)] - row[std::max(x - r, 0)];
        }
    }
    for (int x = 0; x < w; ++x) {
        float sum = 0;
        for (int k = -r; k <= r; ++k) sum += tmp[static_cast<std::size_t>(std::clamp(k, 0, h - 1) * w + x)];
        for (int y = 0; y < h; ++y) {
            out[static_cast<std::size_t>(y * w + x)] = sum / span;
            sum += tmp[static_cast<std::size_t>(std::min(y + r + 1, h - 1) * w + x)] - tmp[static_cast<std::size_t>(std::max(y - r, 0) * w + x)];
        }
    }
    return out;
}

void frameNormals(Atlas &atlas, int index, float lift, float detail) {
    const numen::render::AtlasFrame &f = atlas.frame(index);
    numen::procedural::Image &image = atlas.image();
    int x0 = std::max(0, f.x - 2), y0 = std::max(0, f.y - 2);
    int x1 = std::min(image.width(), f.x + f.width + 2), y1 = std::min(image.height(), f.y + f.height + 2);
    int w = x1 - x0, h = y1 - y0;
    if (w <= 2 || h <= 2) return;
    if (index == atlas.white()) {
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) image.set(x, y, {0.5f, 0.5f, 1, 1});
        return;
    }
    std::size_t n = static_cast<std::size_t>(w * h);
    std::vector<float> alpha(n), height(n);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Rgba c = image.at(x0 + x, y0 + y);
            alpha[static_cast<std::size_t>(y * w + x)] = c.a;
            height[static_cast<std::size_t>(y * w + x)] = (0.3f * c.r + 0.59f * c.g + 0.11f * c.b) * detail;
        }
    if (lift > 0) {
        int r = std::max(1, static_cast<int>(static_cast<float>(std::min(f.width, f.height)) * 0.1f));
        std::vector<float> dome = boxBlur(boxBlur(alpha, w, h, r), w, h, r);
        float scale = static_cast<float>(r) * 1.7f * lift;
        for (std::size_t i = 0; i < n; ++i) height[i] += dome[i] * scale;
    }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int xl = std::max(x - 1, 0), xr = std::min(x + 1, w - 1), yu = std::max(y - 1, 0), yd = std::min(y + 1, h - 1);
            float dx = (height[static_cast<std::size_t>(y * w + xr)] - height[static_cast<std::size_t>(y * w + xl)]) * 0.5f;
            float dy = (height[static_cast<std::size_t>(yu * w + x)] - height[static_cast<std::size_t>(yd * w + x)]) * 0.5f;
            float l = std::sqrt(dx * dx + dy * dy + 1);
            image.set(x0 + x, y0 + y, {-dx / l * 0.5f + 0.5f, -dy / l * 0.5f + 0.5f, 1 / l * 0.5f + 0.5f, alpha[static_cast<std::size_t>(y * w + x)]});
        }
}

}

void blurFrame(Atlas &atlas, int index, int radius) {
    if (index < 0 || index >= atlas.frames() || radius <= 0) return;
    const numen::render::AtlasFrame &f = atlas.frame(index);
    numen::procedural::Image &image = atlas.image();
    int w = f.width, h = f.height;
    if (w < 2 || h < 2) return;
    std::size_t n = static_cast<std::size_t>(w * h);
    std::array<std::vector<float>, 4> channel;
    for (auto &c : channel) c.resize(n);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Rgba c = image.at(f.x + x, f.y + y);
            std::size_t i = static_cast<std::size_t>(y * w + x);
            channel[0][i] = c.r * c.a;
            channel[1][i] = c.g * c.a;
            channel[2][i] = c.b * c.a;
            channel[3][i] = c.a;
        }
    int r = std::max(1, radius / 2);
    for (auto &c : channel)
        for (int pass = 0; pass < 3; ++pass) c = boxBlur(c, w, h, r);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            std::size_t i = static_cast<std::size_t>(y * w + x);
            float a = channel[3][i];
            if (a <= 0.0001f) {
                image.set(f.x + x, f.y + y, {0, 0, 0, 0});
                continue;
            }
            image.set(f.x + x, f.y + y, {channel[0][i] / a, channel[1][i] / a, channel[2][i] / a, a});
        }
}

void normals(Atlas &atlas, const float *relief, int count, float detail) {
    int frames = atlas.frames();
    std::atomic<int> next{0};
    auto work = [&] {
        for (int k = next++; k < frames; k = next++) frameNormals(atlas, k, k < count && relief ? relief[k] : 1, detail);
    };
    unsigned threads = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
    std::vector<std::thread> pool;
    for (unsigned i = 1; i < threads; ++i) pool.emplace_back(work);
    work();
    for (std::thread &t : pool) t.join();
}

}
