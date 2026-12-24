#include "meadow.hpp"
#include "particles.hpp"
#include "volume.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

float meadowHeight(const Meadow &m, Vec2 xz) {
    float layer = static_cast<float>(m.seed & 255u) * 7.31f;
    Vec3 q{xz.x * m.scale, xz.y * m.scale, layer};
    float broad = fbm3(q, 4);
    float swell = fbm3(Vec3{xz.x * m.scale * 0.23f, xz.y * m.scale * 0.23f, layer + 3.7f}, 3);
    return m.amplitude * (broad * 0.6f + swell * 1.4f);
}

Vec3 meadowNormal(const Meadow &m, Vec2 xz) {
    float h = 0.5f;
    float dx = meadowHeight(m, {xz.x + h, xz.y}) - meadowHeight(m, {xz.x - h, xz.y});
    float dz = meadowHeight(m, {xz.x, xz.y + h}) - meadowHeight(m, {xz.x, xz.y - h});
    return normalize(Vec3{-dx / (2 * h), 1, -dz / (2 * h)});
}

float gustAt(const Meadow &m, Vec2 xz, float time) {
    Vec2 moved = xz - m.wind * time;
    float n = noise3({moved.x * m.gustScale, moved.y * m.gustScale, time * 0.15f});
    float fine = noise3({moved.x * m.gustScale * 3.7f, moved.y * m.gustScale * 3.7f, time * 0.4f + 5});
    return std::clamp(0.45f + 0.55f * n + 0.2f * fine, 0.0f, 1.3f) * m.gust;
}

Blade blade(const Meadow &m, int column, int row, float time) {
    std::uint32_t seed = m.seed & 0xFFFFFFu;
    auto cell = static_cast<std::uint32_t>(column) * 73856093u ^ static_cast<std::uint32_t>(row) * 19349663u;
    float jx = random(seed, cell, 0, 70), jz = random(seed, cell, 0, 71);
    Vec2 xz{(static_cast<float>(column) + jx) * m.spacing, (static_cast<float>(row) + jz) * m.spacing};
    Blade b;
    b.root = {xz.x, meadowHeight(m, xz), xz.y};
    b.height = m.bladeHeight * (0.55f + 0.9f * random(seed, cell, 0, 72));
    b.facing = 2 * kPi * random(seed, cell, 0, 73);
    float speed = length(m.wind);
    Vec2 along = speed > 1e-4f ? m.wind * (1 / speed) : Vec2{1, 0};
    float g = gustAt(m, xz, time);
    float sway = 0.15f * std::sin(time * (1.7f + random(seed, cell, 0, 74)) + 6.28f * random(seed, cell, 0, 75));
    float lean = std::clamp(g * (1 - m.stiffness * 0.5f) + sway, -0.3f, 1.2f);
    b.bend = Vec3{along.x * lean, 0, along.y * lean} * b.height;
    float dry = std::clamp(m.dryness + 0.35f * (random(seed, cell, 0, 76) - 0.5f), 0.0f, 1.0f);
    b.colour = m.tip + (m.dry - m.tip) * dry;
    return b;
}

render::MeshData meadowGround(const Meadow &m, Vec2 centre, float size, int cells, Vec3 albedo) {
    render::MeshData mesh;
    cells = std::max(cells, 1);
    Vec2 origin = centre - Vec2{size, size} * 0.5f;
    for (int r = 0; r <= cells; ++r)
        for (int c = 0; c <= cells; ++c) {
            Vec2 xz{origin.x + size * static_cast<float>(c) / static_cast<float>(cells), origin.y + size * static_cast<float>(r) / static_cast<float>(cells)};
            render::Vertex v;
            v.position = {xz.x, meadowHeight(m, xz), xz.y};
            v.normal = meadowNormal(m, xz);
            v.albedo = albedo;
            v.roughness = 0.95f;
            mesh.add(v);
        }
    auto w = static_cast<std::uint32_t>(cells + 1);
    for (std::uint32_t r = 0; r < static_cast<std::uint32_t>(cells); ++r)
        for (std::uint32_t c = 0; c < static_cast<std::uint32_t>(cells); ++c) {
            std::uint32_t i = r * w + c;
            mesh.triangle(i, i + w, i + 1);
            mesh.triangle(i + 1, i + w, i + w + 1);
        }
    return mesh;
}

void pack(const Meadow &m, float *out) {
    const float values[kMeadowFloats] = {
        static_cast<float>(m.seed & 0xFFFFFFu), m.amplitude, m.scale, m.bladeHeight,
        m.bladeWidth, m.spacing, m.radius, m.gust,
        m.wind.x, m.wind.y, m.gustScale, m.stiffness,
        m.root.x, m.root.y, m.root.z, m.dryness,
        m.tip.x, m.tip.y, m.tip.z, 0,
        m.dry.x, m.dry.y, m.dry.z, 0,
        0, 0, 0, 0,
        0, 0, 0, 0,
    };
    std::copy(values, values + kMeadowFloats, out);
}

}
