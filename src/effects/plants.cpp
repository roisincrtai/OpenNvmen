#include "plants.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

render::MeshData pine(const PineRecipe &r) {
    render::MeshData mesh;
    auto add = [&](Vec3 p, Vec3 n, Vec3 albedo, float roughness, float occlusion) {
        render::Vertex v;
        v.position = p;
        v.normal = normalize(n);
        v.albedo = albedo;
        v.roughness = roughness;
        v.occlusion = occlusion;
        mesh.add(v);
    };
    int segments = std::max(r.segments, 5);
    float trunkHeight = r.height * 0.25f;
    float trunk = r.radius * 0.09f;
    for (int s = 0; s <= segments; ++s) {
        float a = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
        Vec3 n{std::cos(a), 0, std::sin(a)};
        add(n * trunk, n, r.bark, 0.9f, 0.6f);
        add(n * (trunk * 0.6f) + Vec3{0, trunkHeight + r.height * 0.2f, 0}, n, r.bark, 0.9f, 0.5f);
    }
    for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) {
        mesh.triangle(s * 2, s * 2 + 1, s * 2 + 2);
        mesh.triangle(s * 2 + 1, s * 2 + 3, s * 2 + 2);
    }
    int tiers = std::max(r.tiers, 1);
    for (int t = 0; t < tiers; ++t) {
        float u = static_cast<float>(t) / static_cast<float>(tiers);
        float base = trunkHeight + (r.height - trunkHeight) * u * 0.92f;
        float tierHeight = (r.height - trunkHeight) * (1.6f / static_cast<float>(tiers)) * (1 - u * 0.25f);
        float spread = r.radius * (1 - u * 0.85f) * (0.9f + 0.2f * random(r.seed, static_cast<std::uint32_t>(t), 0, 50));
        float twist = 2 * kPi * random(r.seed, static_cast<std::uint32_t>(t), 0, 51);
        auto tip = static_cast<std::uint32_t>(mesh.vertexCount());
        float tipOcclusion = 0.9f;
        add({0, base + tierHeight, 0}, {0, 1, 0}, r.needles + (r.snowColour - r.needles) * (r.snow * 0.9f), 0.8f, tipOcclusion);
        auto ring = static_cast<std::uint32_t>(mesh.vertexCount());
        for (int s = 0; s <= segments; ++s) {
            float a = 2 * kPi * static_cast<float>(s % segments) / static_cast<float>(segments) + twist;
            float jag = 1 + r.ragged * (2 * random(r.seed, static_cast<std::uint32_t>(t * 97 + s % segments), 1, 52) - 1);
            float reach = spread * jag;
            float drop = r.droop * reach * (0.8f + 0.4f * random(r.seed, static_cast<std::uint32_t>(t * 97 + s % segments), 1, 53));
            Vec3 rim{std::cos(a) * reach, base - drop, std::sin(a) * reach};
            Vec3 slopeUp = normalize(Vec3{std::cos(a) * tierHeight, reach, std::sin(a) * tierHeight});
            float snowy = std::clamp(r.snow * (0.7f + 0.6f * random(r.seed, static_cast<std::uint32_t>(t * 97 + s % segments), 1, 54)), 0.0f, 1.0f);
            add(rim, slopeUp, r.needles + (r.snowColour - r.needles) * snowy, 0.85f, 0.55f + 0.3f * u);
        }
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) mesh.triangle(tip, ring + s + 1, ring + s);
        auto under = static_cast<std::uint32_t>(mesh.vertexCount());
        add({0, base + tierHeight * 0.15f, 0}, {0, -1, 0}, r.needles * 0.6f, 0.9f, 0.3f);
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) mesh.triangle(under, ring + s, ring + s + 1);
    }
    return mesh;
}

}
