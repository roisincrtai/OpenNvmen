#include "lightning.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

namespace {

struct Dice {
    std::uint32_t seed;
    std::uint32_t count = 0;
    float next() { return random(seed, count++, 0, 21); }
    float signedNext() { return next() * 2 - 1; }
};

Vec3 sideways(Vec3 along, Dice &dice) {
    Vec3 w = normalize(along);
    Vec3 helper = std::fabs(w.y) < 0.95f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 u = normalize(cross(helper, w));
    Vec3 v = cross(w, u);
    float angle = 2 * kPi * dice.next();
    return u * std::cos(angle) + v * std::sin(angle);
}

std::vector<Vec3> jagged(Vec3 start, Vec3 end, int detail, float jag, Dice &dice) {
    std::vector<Vec3> points{start, end};
    float scale = jag;
    for (int pass = 0; pass < detail; ++pass) {
        std::vector<Vec3> finer;
        finer.reserve(points.size() * 2);
        for (std::size_t i = 0; i + 1 < points.size(); ++i) {
            Vec3 a = points[i], b = points[i + 1];
            Vec3 along = b - a;
            float span = length(along);
            Vec3 middle = (a + b) * 0.5f + sideways(along, dice) * (span * scale * (0.4f + 0.6f * dice.next()));
            finer.push_back(a);
            finer.push_back(middle);
        }
        finer.push_back(points.back());
        points = std::move(finer);
        scale *= 0.92f;
    }
    return points;
}

void grow(Bolt &out, Vec3 start, Vec3 end, int level, const BoltRecipe &recipe, float width, float brightness, Dice &dice) {
    int detail = std::max(recipe.detail - level, 3);
    std::vector<Vec3> points = jagged(start, end, detail, recipe.jag, dice);
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        float t = static_cast<float>(i) / static_cast<float>(points.size() - 1);
        float taper = level == 0 ? 1 - 0.35f * t : 1 - 0.8f * t;
        out.segments.push_back({points[i], points[i + 1], width * taper, brightness * (level == 0 ? 1 : 1 - 0.5f * t), level});
    }
    if (level >= recipe.levels) return;
    float total = length(end - start);
    for (std::size_t i = 1; i + 2 < points.size(); ++i) {
        float t = static_cast<float>(i) / static_cast<float>(points.size() - 1);
        float chance = recipe.branching * (1 - t) * 8 / static_cast<float>(points.size());
        if (dice.next() >= chance) continue;
        Vec3 along = normalize(points[i + 1] - points[i]);
        Vec3 out2 = normalize(along + sideways(along, dice) * (0.5f + 0.7f * dice.next()));
        float reach = total * recipe.branchLength * (1 - t) * (0.5f + 0.5f * dice.next());
        grow(out, points[i], points[i] + out2 * reach, level + 1, recipe, width * 0.45f, brightness * 0.55f, dice);
    }
}

}

Bolt bolt(const BoltRecipe &recipe) {
    Bolt out;
    Dice dice{mix(recipe.seed * 7919u + 13u)};
    grow(out, recipe.start, recipe.end, 0, recipe, recipe.width, 1, dice);
    for (const Segment &s : out.segments) {
        out.bounds.include(s.a);
        out.bounds.include(s.b);
        if (s.level == 0) out.length += length(s.b - s.a);
    }
    return out;
}

render::MeshData boltMesh(const Bolt &bolt, Vec3 colour) {
    render::MeshData mesh;
    for (const Segment &s : bolt.segments) {
        Vec3 along = s.b - s.a;
        if (length(along) < 1e-4f) continue;
        Vec3 w = normalize(along);
        Vec3 helper = std::fabs(w.y) < 0.95f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        Vec3 u = normalize(cross(helper, w));
        Vec3 v = cross(w, u);
        for (Vec3 side : {u, v}) {
            auto first = static_cast<std::uint32_t>(mesh.vertexCount());
            float half = s.width * 0.5f;
            for (int k = 0; k < 4; ++k) {
                render::Vertex vertex;
                Vec3 end = k < 2 ? s.a : s.b;
                float across = (k % 2 == 0) ? -1.0f : 1.0f;
                vertex.position = end + side * (half * across);
                vertex.normal = cross(side, w);
                vertex.albedo = colour * s.brightness;
                vertex.roughness = 1;
                vertex.sunlight = 0;
                vertex.occlusion = across;
                vertex.depth = static_cast<float>(s.level);
                mesh.add(vertex);
            }
            mesh.triangle(first, first + 1, first + 3);
            mesh.triangle(first, first + 3, first + 2);
        }
    }
    return mesh;
}

float flicker(float since, std::uint32_t seed) {
    if (since < 0) return 0;
    int strokes = 2 + static_cast<int>(random(seed, 0, 0, 30) * 3);
    float total = 0, offset = 0;
    for (int k = 0; k < strokes; ++k) {
        if (k > 0) offset += 0.05f + 0.09f * random(seed, static_cast<std::uint32_t>(k), 0, 31);
        float d = since - offset;
        if (d >= 0) total += (k == 0 ? 1.0f : 0.75f) * std::exp(-d / 0.04f);
    }
    total += 0.12f * std::exp(-since / 0.35f);
    return std::min(total, 1.5f);
}

Strike strike(std::uint32_t seed, float time, float interval, float jitter) {
    Strike out;
    if (interval <= 0 || time < 0) return out;
    auto k = static_cast<int>(std::floor(time / interval));
    for (int index = k; index >= std::max(k - 2, 0); --index) {
        std::uint32_t own = mix(seed * 2654435769u ^ static_cast<std::uint32_t>(index));
        float at = (static_cast<float>(index) + jitter * random(own, 0, 0, 32)) * interval;
        float since = time - at;
        if (since < 0) continue;
        if (since > 1.5f) break;
        out.index = index;
        out.since = since;
        out.seed = own;
        out.brightness = flicker(since, own);
        return out;
    }
    return out;
}

}
