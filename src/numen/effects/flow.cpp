#include "flow.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

namespace {

Vec2 slope(const procedural::Heightfield &field, Vec2 at) {
    float h = field.spacing;
    float dx = field.sample({at.x + h, at.y}) - field.sample({at.x - h, at.y});
    float dz = field.sample({at.x, at.y + h}) - field.sample({at.x, at.y - h});
    return {dx / (2 * h), dz / (2 * h)};
}

Vec2 unitOf(Vec2 v) {
    float l = length(v);
    return l > 1e-8f ? v * (1 / l) : Vec2{0, 0};
}

}

std::vector<Vec3> downhill(const procedural::Heightfield &field, const FlowRecipe &recipe) {
    std::vector<Vec3> path;
    Vec2 at = recipe.start;
    if (!field.covers(at)) return path;
    path.push_back({at.x, field.sample(at), at.y});
    Vec2 heading = unitOf(slope(field, at) * -1.0f);
    int climbing = 0;
    for (int i = 0; i < recipe.steps; ++i) {
        Vec2 g = slope(field, at);
        float steep = length(g);
        Vec2 down = steep > 1e-8f ? g * (-1 / steep) : heading;
        float wander = recipe.meander * (2 * random(recipe.seed, static_cast<std::uint32_t>(i / 6), 0, 40) - 1);
        float c = std::cos(wander), s = std::sin(wander);
        down = {down.x * c - down.y * s, down.x * s + down.y * c};
        heading = unitOf(heading * recipe.inertia + down * (1 - recipe.inertia));
        if (length(heading) < 0.5f) heading = down;
        Vec2 next = at + heading * recipe.step;
        if (!field.covers(next)) break;
        float before = field.sample(at), after = field.sample(next);
        climbing = after > before ? climbing + 1 : 0;
        at = next;
        path.push_back({at.x, after, at.y});
        if (after < recipe.stopBelow || climbing > 4 || (steep < recipe.flat && i > 8)) break;
    }
    return path;
}

float pathLength(const std::vector<Vec3> &path) {
    float total = 0;
    for (std::size_t i = 1; i < path.size(); ++i) total += length(path[i] - path[i - 1]);
    return total;
}

render::MeshData ribbon(const procedural::Heightfield &field, const std::vector<Vec3> &path, const RibbonRecipe &recipe) {
    render::MeshData mesh;
    if (path.size() < 2) return mesh;
    float total = std::max(pathLength(path), 1e-3f);
    int across = std::max(recipe.across, 1);
    float distance = 0;
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i > 0) distance += length(path[i] - path[i - 1]);
        Vec3 a = path[i == 0 ? 0 : i - 1], b = path[i + 1 < path.size() ? i + 1 : i];
        Vec2 tangent = unitOf({b.x - a.x, b.z - a.z});
        Vec2 side{-tangent.y, tangent.x};
        float u = distance / total;
        float width = recipe.width + (recipe.widthEnd - recipe.width) * u;
        float start = std::clamp(distance / std::max(width, 1.0f), 0.0f, 1.0f);
        for (int j = 0; j <= across; ++j) {
            float k = 2 * static_cast<float>(j) / static_cast<float>(across) - 1;
            Vec2 xz = Vec2{path[i].x, path[i].z} + side * (k * width * 0.5f * (0.35f + 0.65f * start));
            render::Vertex v;
            float ground = field.sample(xz);
            v.position = {xz.x, ground + recipe.lift + recipe.bulge * (1 - k * k), xz.y};
            v.normal = field.normalAt(xz);
            v.albedo = recipe.albedo;
            v.roughness = recipe.roughness;
            v.occlusion = k;
            v.depth = distance;
            mesh.add(v);
        }
        if (i == 0) continue;
        auto row = static_cast<std::uint32_t>(i * static_cast<std::size_t>(across + 1));
        auto previous = row - static_cast<std::uint32_t>(across + 1);
        for (int j = 0; j < across; ++j) {
            auto q = static_cast<std::uint32_t>(j);
            mesh.triangle(previous + q, row + q, row + q + 1);
            mesh.triangle(previous + q, row + q + 1, previous + q + 1);
        }
    }
    return mesh;
}

}
