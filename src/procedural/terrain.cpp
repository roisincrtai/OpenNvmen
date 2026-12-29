#include "terrain.hpp"

#include "jobs.hpp"

#include <algorithm>
#include <cmath>

namespace nvmen::procedural {

namespace {

float smooth(float edge0, float edge1, float x) {
    float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

}

Heightfield::Heightfield(int columns, int rows, float spacing, Vec2 origin)
    : columns(columns), rows(rows), spacing(spacing), origin(origin),
      heights(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), 0.0f) {}

float Heightfield::at(int column, int row) const {
    column = std::clamp(column, 0, columns - 1);
    row = std::clamp(row, 0, rows - 1);
    return heights[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(column)];
}

void Heightfield::set(int column, int row, float height) {
    heights[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) + static_cast<std::size_t>(column)] = height;
}

float Heightfield::sample(Vec2 xz) const {
    float gx = (xz.x - origin.x) / spacing, gz = (xz.y - origin.y) / spacing;
    gx = std::clamp(gx, 0.0f, static_cast<float>(columns - 1));
    gz = std::clamp(gz, 0.0f, static_cast<float>(rows - 1));
    int c = std::min(static_cast<int>(gx), columns - 2 < 0 ? 0 : columns - 2);
    int r = std::min(static_cast<int>(gz), rows - 2 < 0 ? 0 : rows - 2);
    float u = gx - static_cast<float>(c), v = gz - static_cast<float>(r);
    float a = at(c, r), b = at(c + 1, r), d = at(c, r + 1), e = at(c + 1, r + 1);
    float top = a + (b - a) * u, bottom = d + (e - d) * u;
    return top + (bottom - top) * v;
}

Vec3 Heightfield::position(int column, int row) const {
    return {origin.x + static_cast<float>(column) * spacing, at(column, row), origin.y + static_cast<float>(row) * spacing};
}

Vec3 Heightfield::normal(int column, int row) const {
    float dx = at(column + 1, row) - at(column - 1, row);
    float dz = at(column, row + 1) - at(column, row - 1);
    float wx = static_cast<float>((column + 1 < columns ? column + 1 : column) - (column > 0 ? column - 1 : column)) * spacing;
    float wz = static_cast<float>((row + 1 < rows ? row + 1 : row) - (row > 0 ? row - 1 : row)) * spacing;
    return normalize(Vec3{-dx / (wx > 0 ? wx : spacing), 1, -dz / (wz > 0 ? wz : spacing)});
}

Vec3 Heightfield::normalAt(Vec2 xz) const {
    float h = spacing;
    float dx = sample(xz + Vec2{h, 0}) - sample(xz - Vec2{h, 0});
    float dz = sample(xz + Vec2{0, h}) - sample(xz - Vec2{0, h});
    return normalize(Vec3{-dx / (2 * h), 1, -dz / (2 * h)});
}

Vec2 Heightfield::size() const {
    return {static_cast<float>(columns - 1) * spacing, static_cast<float>(rows - 1) * spacing};
}

bool Heightfield::covers(Vec2 xz) const {
    Vec2 s = size();
    return xz.x >= origin.x && xz.y >= origin.y && xz.x <= origin.x + s.x && xz.y <= origin.y + s.y;
}

Bounds3 Heightfield::bounds() const {
    Bounds3 b;
    if (heights.empty()) return b;
    auto [low, high] = std::minmax_element(heights.begin(), heights.end());
    Vec2 s = size();
    b.include(Vec3{origin.x, *low, origin.y});
    b.include(Vec3{origin.x + s.x, *high, origin.y + s.y});
    return b;
}

Heightfield generate(const TerrainRecipe &recipe) {
    int n = std::max(recipe.resolution, 2);
    float spacing = recipe.size / static_cast<float>(n - 1);
    Vec2 origin = recipe.centre - Vec2{recipe.size * 0.5f, recipe.size * 0.5f};
    Heightfield field(n, n, spacing, origin);
    Noise noise(recipe.seed);
    Noise detail(recipe.seed * 31u + 7u);
    Fractal hills{5, 1 / recipe.hillScale, 2.0f, 0.5f};
    Fractal mountains{recipe.octaves, 1 / recipe.mountainScale, 2.03f, 0.5f};
    Fractal ridges{recipe.octaves, 1 / recipe.mountainScale, 2.07f, 0.52f};
    Fractal cover{3, 1 / (recipe.mountainScale * 2.5f), 2.0f, 0.5f};
    Fractal twist{3, 1 / recipe.warpScale, 2.0f, 0.5f};
    for (int row = 0; row < n; ++row) {
        for (int column = 0; column < n; ++column) {
            Vec2 p{origin.x + static_cast<float>(column) * spacing, origin.y + static_cast<float>(row) * spacing};
            Vec2 w = noise.warp(p, twist, recipe.warp);
            float hill = noise.fbm(w, hills) * recipe.hillHeight;
            float eroded = detail.eroded(w, mountains) * 0.5f + 0.5f;
            float ridge = noise.ridged(w + Vec2{311.0f, -97.0f}, ridges);
            float shape = eroded * (1 - recipe.ridgeShare) + ridge * recipe.ridgeShare;
            shape = std::pow(std::max(shape, 0.0f), recipe.peakSharpness);
            float mask = smooth(-0.35f, 0.45f, noise.fbm(p, cover) + (recipe.mountainCover - 0.5f) * 1.6f);
            float height = recipe.baseHeight + hill + shape * mask * recipe.mountainHeight;
            for (const Basin &basin : recipe.basins) {
                float d = length(p - basin.centre) / std::max(basin.radius, 1e-3f);
                float carve = 1 - smooth(1 - basin.rim, 1 + basin.rim, d);
                float bowl = basin.floor + (height - basin.floor) * std::min(1.0f, std::pow(d, basin.shape) * 0.85f);
                height = height + (bowl - height) * carve;
            }
            field.set(column, row, height);
        }
    }
    return field;
}

float sunVisibility(const Heightfield &field, Vec3 point, Vec3 towardSun, float softness) { return sunVisibility(field, point, towardSun, softness, field.bounds().upper.y); }

float sunVisibility(const Heightfield &field, Vec3 point, Vec3 towardSun, float softness, float top) {
    Vec3 dir = normalize(towardSun);
    float flat = std::sqrt(dir.x * dir.x + dir.z * dir.z);
    if (dir.y <= 0) return 0;
    if (flat < 1e-4f) return 1;
    float rise = dir.y / flat;
    Vec2 step{dir.x / flat, dir.z / flat};
    float result = 1;
    float t = field.spacing * 0.75f;
    Vec2 start{point.x, point.z};
    float limit = length(field.size()) * 1.5f;
    while (t < limit) {
        Vec2 at = start + step * t;
        if (!field.covers(at)) break;
        float ray = point.y + rise * t;
        if (ray > top) break;
        float gap = ray - field.sample(at);
        float shade = gap / (softness * t);
        result = std::min(result, shade);
        if (result <= 0) return 0;
        t += std::max(field.spacing * 0.75f, t * 0.04f);
    }
    return std::clamp(result, 0.0f, 1.0f);
}

std::vector<float> sunVisibility(const Heightfield &field, Vec3 towardSun, float softness) {
    std::vector<float> out(field.heights.size(), 1.0f);
    const float top = field.bounds().upper.y;
    JobSystem::engine().parallelFor(0, static_cast<std::size_t>(std::max(field.rows, 0)), 8, [&](std::size_t first, std::size_t last) {
        for (std::size_t row = first; row < last; ++row)
            for (int column = 0; column < field.columns; ++column) {
                Vec3 p = field.position(column, static_cast<int>(row));
                p.y += 0.5f;
                out[row * static_cast<std::size_t>(field.columns) + static_cast<std::size_t>(column)] = sunVisibility(field, p, towardSun, softness, top);
            }
    });
    return out;
}

std::vector<float> occlusion(const Heightfield &field, float radius) {
    std::vector<float> out(field.heights.size(), 1.0f);
    const Vec2 directions[8] = {{1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f},
                                {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f}};
    for (int row = 0; row < field.rows; ++row)
        for (int column = 0; column < field.columns; ++column) {
            Vec3 p = field.position(column, row);
            float open = 0;
            for (const Vec2 &d : directions) {
                float steepest = 0;
                for (float r = radius * 0.125f; r <= radius; r *= 2) {
                    float h = field.sample(Vec2{p.x, p.z} + d * r) - p.y;
                    steepest = std::max(steepest, h / r);
                }
                open += 1 / (1 + steepest * steepest);
            }
            out[static_cast<std::size_t>(row) * static_cast<std::size_t>(field.columns) + static_cast<std::size_t>(column)] = open / 8;
        }
    return out;
}

}
