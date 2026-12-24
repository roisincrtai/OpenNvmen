#include "../check.hpp"
#include "camera.hpp"
#include "frame.hpp"
#include "lights.hpp"
#include "mesh.hpp"
#include "rendering.hpp"
#include "texture.hpp"

#include <algorithm>
#include <cmath>
#include <set>

using namespace numen;
using namespace numen::render;
using numen::testing::check;

namespace {

void textures() {
    check(mipCount(1, 1) == 1 && mipCount(256, 256) == 9 && mipCount(512, 128) == 10, "a mip chain halves down to one texel");
    check(std::abs(decodeSrgb(0) - 0) < 1e-6f && std::abs(decodeSrgb(1) - 1) < 1e-5f && std::abs(decodeSrgb(0.5f) - 0.214f) < 0.002f,
          "sRGB decoding follows the standard curve");
    std::vector<std::uint8_t> checker(4 * 4 * 4);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            std::uint8_t v = (x + y) % 2 ? 255 : 0;
            for (int c = 0; c < 3; ++c) checker[static_cast<std::size_t>((y * 4 + x) * 4 + c)] = v;
            checker[static_cast<std::size_t>((y * 4 + x) * 4 + 3)] = 255;
        }
    TextureData colour = makeTexture(4, 4, Encoding::Srgb, checker);
    check(colour.levelCount() == 3 && colour.levelWidth(2) == 1 && colour.levelSize(1) == 2 * 2 * 4, "a texture carries its whole mip chain");
    Vec4 last = colour.texel(2, 0, 0);
    check(std::abs(last.x - 0.5f) < 0.02f, "colour mips average light, not encoded values");
    TextureData data = makeTexture(4, 4, Encoding::Linear, checker);
    check(std::abs(data.texel(2, 0, 0).x - 0.5f) < 0.01f, "data mips average their values");
    TextureData flat = solidTexture({0.5f, 0.5f, 1, 1}, Encoding::Normal);
    const std::uint8_t *p = flat.levelBytes(0);
    check(flat.width == 1 && p[0] == 128 && p[1] == 128 && p[2] == 255, "a flat normal map is 128, 128, 255");

    HeightMap bump;
    bump.width = bump.height = 16;
    bump.texelMetres = 0.01f;
    bump.values.assign(256, 0);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) bump.values[static_cast<std::size_t>(y * 16 + x)] = 0.002f * std::sin(x * 2 * kPi / 16);
    TextureData normals = normalsFromHeight(bump, 1);
    Vec4 rising = normals.texel(0, 0, 4), falling = normals.texel(0, 8, 4);
    check(rising.x < 0.5f && falling.x > 0.5f && std::abs(rising.y - 0.5f) < 0.02f, "a slope tilts the normal away from the rise");
    std::vector<float> ao = cavity(bump, 2, 1);
    check(ao.size() == 256 && *std::min_element(ao.begin(), ao.end()) >= 0.2f && *std::max_element(ao.begin(), ao.end()) <= 1, "cavity stays in range");

    float a = periodicFbm(0.0f, 0.3f, 4, 4, 4, 7), b = periodicFbm(4.0f, 0.3f, 4, 4, 4, 7);
    check(std::abs(a - b) < 1e-4f, "periodic noise tiles");

    for (SurfaceKind kind : {SurfaceKind::Bricks, SurfaceKind::Planks, SurfaceKind::Tiles, SurfaceKind::Cobbles, SurfaceKind::Concrete, SurfaceKind::Rock,
                             SurfaceKind::Metal, SurfaceKind::Rust, SurfaceKind::Sand, SurfaceKind::Marble, SurfaceKind::Plaster, SurfaceKind::Asphalt,
                             SurfaceKind::Grass, SurfaceKind::Earth, SurfaceKind::Snow, SurfaceKind::Ripstop, SurfaceKind::Fleece}) {
        SurfaceRecipe recipe = surfaceRecipe(kind, 3);
        recipe.size = 64;
        SurfaceMaps maps = computeSurface(recipe);
        SurfaceMaps again = computeSurface(recipe);
        bool same = maps.albedo.levels == again.albedo.levels && maps.normal.levels == again.normal.levels && maps.orm.levels == again.orm.levels;
        check(same, "a computed surface is the same each time");
        check(maps.albedo.width == 64 && maps.albedo.levelCount() == 7 && maps.normal.encoding == Encoding::Normal && maps.orm.encoding == Encoding::Linear,
              "a computed surface has mipmapped albedo, normal and ORM maps");
        Vec4 albedo = maps.albedo.average(maps.albedo.levelCount() - 1);
        check(albedo.x > 0.02f && albedo.x < (kind == SurfaceKind::Snow ? 1.0f : 0.9f) && albedo.y > 0.02f && albedo.z > 0.01f, "a computed surface has a believable albedo");
        Vec4 orm = maps.orm.average(maps.orm.levelCount() - 1);
        check(orm.x > 0.4f && orm.x <= 1 && orm.y > 0.05f && orm.y <= 1, "a computed surface keeps occlusion and roughness in range");
        bool metallic = kind == SurfaceKind::Metal;
        check(metallic ? orm.z > 0.5f : orm.z < 0.5f, "only metal surfaces are metallic");
        check(tilesPerMetre(maps) > 0, "a computed surface states its size");
        Vec4 n = maps.normal.average(maps.normal.levelCount() - 1);
        check(n.z > 0.7f, "a computed normal map faces out on average");
        Vec4 left = maps.albedo.texel(0, 0, 10), right = maps.albedo.texel(0, 63, 10), next = maps.albedo.texel(0, 1, 10);
        float seam = std::abs(left.x - right.x), step = std::abs(left.x - next.x);
        check(seam < step + 0.25f, "a computed surface tiles without a seam");
    }

    auto layer = [](SurfaceKind kind) {
        SurfaceRecipe recipe = surfaceRecipe(kind, 5);
        recipe.size = 32;
        return computeSurface(recipe);
    };
    Vec3 rockColour{0.2f, 0.18f, 0.16f}, keep{-1, -1, -1};
    SurfaceMaps atlas = terrainAtlas(layer(SurfaceKind::Rock), layer(SurfaceKind::Grass), layer(SurfaceKind::Sand), SurfaceMaps{}, rockColour, keep, keep, keep);
    check(atlas.albedo.width == 96 && atlas.normal.width == 96 && atlas.orm.width == 96 && atlas.normal.encoding == Encoding::Normal,
          "a terrain atlas puts four layers side by side");
    double sum[3] = {0, 0, 0};
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            Vec4 t = atlas.albedo.texel(0, x + 8, y + 8);
            sum[0] += t.x;
            sum[1] += t.y;
            sum[2] += t.z;
        }
    check(std::abs(sum[0] / 1024 - rockColour.x) < 0.02 && std::abs(sum[2] / 1024 - rockColour.z) < 0.02, "a terrain layer takes the palette's colour on average");
    bool wrapped = true;
    for (int k = 0; k < 48; ++k)
        for (int m = 0; m < 8; ++m) {
            wrapped = wrapped && atlas.albedo.texel(0, m, k) == atlas.albedo.texel(0, m + 32, k) && atlas.albedo.texel(0, 40 + m, k) == atlas.albedo.texel(0, 8 + m, k);
            wrapped = wrapped && atlas.albedo.texel(0, k, m) == atlas.albedo.texel(0, k, m + 32) && atlas.albedo.texel(0, k, 40 + m) == atlas.albedo.texel(0, k, 8 + m);
        }
    check(wrapped, "each layer continues into a margin of its own, so that no other layer shows at its edge");
    Vec4 missing = atlas.normal.texel(0, 60, 60);
    check(missing.z > 0.99f, "a missing layer gets a flat normal");
}

bool unit(Vec3 v) { return std::abs(length(v) - 1) < 1e-3f; }

void surfaces() {
    MeshData flat = plane({0, 0}, {4, 2}, 2, 1, {0.5f, 0.5f, 0.5f}, 0.8f);
    check(flat.hasSurface() && flat.layout() == VertexLayout::Surface && flat.surface.size() == flat.vertexCount() * kSurfaceFloats,
          "a plane carries UVs and tangents");
    Vertex corner = flat.vertex(0);
    check(unit(Vec3{corner.tangent.x, corner.tangent.y, corner.tangent.z}) && std::abs(dot(Vec3{corner.tangent.x, corner.tangent.y, corner.tangent.z}, corner.normal)) < 1e-4f &&
              std::abs(std::abs(corner.tangent.w) - 1) < 1e-6f,
          "a plane's tangent is a unit vector across its normal");
    float spanU = 0;
    for (std::size_t i = 0; i < flat.vertexCount(); ++i) spanU = std::max(spanU, std::abs(flat.vertex(i).uv.x - corner.uv.x));
    check(std::abs(spanU - 4) < 1e-3f, "built-in UVs are in metres");

    for (const MeshData &shape : {box({1, 2, 3}, {0.5f, 0.5f, 0.5f}, 0.5f), sphere(1, 16, 8, {0.5f, 0.5f, 0.5f}, 0.5f),
                                  cylinder(1, 2, 12, {0.5f, 0.5f, 0.5f}, 0.5f)}) {
        bool ok = shape.hasSurface();
        for (std::size_t i = 0; ok && i < shape.vertexCount(); ++i) {
            Vertex v = shape.vertex(i);
            Vec3 t{v.tangent.x, v.tangent.y, v.tangent.z};
            ok = unit(t) && std::abs(dot(t, v.normal)) < 2e-3f && std::abs(std::abs(v.tangent.w) - 1) < 1e-6f;
        }
        check(ok, "built-in shapes carry unit tangents across their normals");
    }

    MeshData plain;
    for (Vec3 p : {Vec3{0, 0, 0}, Vec3{1, 0, 0}, Vec3{0, 0, -1}}) {
        Vertex v;
        v.position = p;
        plain.add(v);
    }
    plain.triangle(0, 1, 2);
    check(!plain.hasSurface() && plain.layout() == VertexLayout::Base, "a mesh without UVs keeps the base layout");
    projectSurface(plain, Projection::Planar, 1);
    Vertex projected = plain.vertex(1);
    check(plain.hasSurface() && std::abs(projected.uv.x - 1) < 1e-4f && unit(Vec3{projected.tangent.x, projected.tangent.y, projected.tangent.z}),
          "projection adds UVs and tangents to any mesh");

    MeshData joined;
    append(joined, plain, Transform{});
    append(joined, flat, Transform{});
    check(joined.hasSurface() && joined.vertexCount() == plain.vertexCount() + flat.vertexCount(), "joining meshes keeps the surface stream whole");
    Transform mirrored;
    mirrored.scale = {-1, 1, 1};
    MeshData flipped;
    append(flipped, flat, mirrored);
    check(flipped.vertex(0).tangent.w == -flat.vertex(0).tangent.w, "a mirrored part flips its tangent sign");

    std::vector<float> out(flat.vertexCount() * kSurfaceFloats);
    copySurface(flat, out.data());
    check(out[0] == flat.vertex(0).uv.x && out[2] == flat.vertex(0).tangent.x, "the surface stream is UV then tangent");

    Material material;
    material.surface.uvScale = {2, 3};
    float draw[kDrawFloats] = {};
    Camera camera;
    packDraw(material, Transform{}, camera, kMapAlbedo | kMapNormal, true, draw);
    bool found = false;
    for (int i = 0; i + 3 < kPreviousModelOffset; ++i)
        if (draw[i] == 1 && draw[i + 1] == 1 && draw[i + 2] == 0 && draw[i + 3] == 0 && draw[i + 4] == 2 && draw[i + 5] == 3) found = true;
    check(found, "draw constants carry the texture maps and UV scale");
    check(draw[kPreviousModelOffset] == 1 && draw[kPreviousModelOffset + 5] == 1, "draw constants carry the previous model matrix");
    check(draw[kPreviousModelOffset + 16] == 0, "a surface without clear coat has none");
    Material lacquered;
    lacquered.surface.clearCoat = 0.8f;
    lacquered.surface.clearCoatRoughness = 0.1f;
    lacquered.surface.clearCoatMask = true;
    float coated[kDrawFloats] = {};
    packDraw(lacquered, Transform{}, camera, kMapOrm, true, coated);
    check(coated[kPreviousModelOffset + 16] == 0.8f && coated[kPreviousModelOffset + 17] == 0.1f && coated[kPreviousModelOffset + 18] == 1,
          "draw constants carry the clear coat, its roughness and its ORM alpha mask");
    packDraw(lacquered, Transform{}, camera, kMapAlbedo, true, coated);
    check(coated[kPreviousModelOffset + 18] == 0, "the coat mask needs an ORM map");
}

Camera viewer() {
    Camera c;
    c.position = {0, 2, 10};
    c.target = {0, 2, 0};
    c.nearPlane = 0.1f;
    c.farPlane = 200;
    return c;
}

void lights() {
    Vec3 warm = blackbody(2700), cool = blackbody(9000), white = blackbody(6500);
    check(warm.x > warm.y && warm.y > warm.z && cool.z > cool.x, "blackbody colours run from warm to cool");
    check(std::abs(white.x - white.z) < 0.15f, "6500 K is near white");

    scene::Light bulb;
    bulb.kind = scene::LightKind::Point;
    bulb.intensity = 100;
    check(effectiveRange(bulb) > 0 && std::isfinite(effectiveRange(bulb)), "an unbounded light gets a finite reach");
    bulb.range = 5;
    check(std::abs(effectiveRange(bulb) - 5) < 1e-4f, "a bounded light keeps its range");

    for (int face = 0; face < 6; ++face) {
        Vec3 axis{face == 0 ? 1.0f : face == 1 ? -1.0f : 0.0f, face == 2 ? 1.0f : face == 3 ? -1.0f : 0.0f, face == 4 ? 1.0f : face == 5 ? -1.0f : 0.0f};
        check(cubeFace(axis) == face, "a direction picks its cube face");
        Mat4 vp = faceViewProjection({0, 0, 0}, face, 0.1f, 10, ClipDepth::ZeroToOne);
        Vec3 centre = vp.transformPoint(axis * 3);
        check(std::abs(centre.x) < 1e-3f && std::abs(centre.y) < 1e-3f && centre.z > 0 && centre.z < 1, "a cube face looks along its axis");
    }

    Camera camera = viewer();
    LightList list;
    scene::Light lamp;
    lamp.kind = scene::LightKind::Point;
    lamp.intensity = 50;
    lamp.range = 3;
    int near = list.add(lamp, {0, 2, 5}, {0, -1, 0}, {1, 0, 0});
    int far = list.add(lamp, {40, 2, -60}, {0, -1, 0}, {1, 0, 0});
    scene::Light spot;
    spot.kind = scene::LightKind::Spot;
    spot.intensity = 200;
    spot.range = 20;
    spot.outerConeAngle = 0.5f;
    spot.innerConeAngle = 0.3f;
    list.add(spot, {0, 8, 0}, {0, -1, 0}, {1, 0, 0});
    scene::Light behind = lamp;
    list.add(behind, {0, 2, 30}, {0, -1, 0}, {1, 0, 0});
    list.build(camera, 16.0f / 9, ClusterSettings{}, LocalShadowSettings{}, ClipDepth::ZeroToOne);
    check(list.count() == 4 && list.lightFloats() == 4 * kLightFloats, "each light takes five vectors");
    check(list.clusterCount() == static_cast<std::size_t>(16 * 9 * 24), "the cluster grid is 16 by 9 by 24");

    float tanY = std::tan(camera.verticalFov * 0.5f), tanX = tanY * 16.0f / 9;
    Vec3 there{0, 0, 5};
    int cluster = list.clusterAt(there, tanX, tanY);
    std::vector<int> in = list.lightsIn(cluster);
    check(std::find(in.begin(), in.end(), near) != in.end(), "a light is listed in the clusters it reaches");
    check(std::find(in.begin(), in.end(), far) == in.end(), "a far light is not listed where it cannot reach");
    bool behindListed = false;
    for (int c = 0; c < static_cast<int>(list.clusterCount()); ++c) {
        std::vector<int> l = list.lightsIn(c);
        if (std::find(l.begin(), l.end(), 3) != l.end()) behindListed = true;
    }
    check(!behindListed, "a light wholly behind the camera is culled");

    check(list.shadowTileCount() >= 7, "shadowed lights get atlas tiles");
    std::set<std::pair<int, int>> corners;
    bool inside = true;
    for (int i = 0; i < list.shadowTileCount(); ++i) {
        const ShadowTile &t = list.shadowTile(i);
        corners.insert({static_cast<int>(t.rect.x * 4096), static_cast<int>(t.rect.y * 4096)});
        inside = inside && t.rect.x >= 0 && t.rect.y >= 0 && t.rect.x + t.rect.z <= 1.0001f && t.rect.y + t.rect.w <= 1.0001f;
    }
    check(inside && static_cast<int>(corners.size()) == list.shadowTileCount(), "shadow tiles fit the atlas without overlapping");

    LocalShadowSettings off;
    off.enabled = false;
    list.build(camera, 16.0f / 9, ClusterSettings{}, off, ClipDepth::ZeroToOne);
    check(list.shadowTileCount() == 0, "local shadows can be turned off");
}

void rendering() {
    std::set<std::pair<float, float>> seen;
    for (int i = 0; i < 8; ++i) {
        Vec2 j = jitterFor(i);
        check(std::abs(j.x) <= 0.5f && std::abs(j.y) <= 0.5f, "jitter stays within a pixel");
        seen.insert({j.x, j.y});
    }
    check(seen.size() == 8, "eight jitter samples differ");

    Environment environment;
    environment.sun.elevation = 0.6f;
    Camera camera = viewer();
    CascadeSettings settings;
    Cascades cascades = cascadesFor(environment, settings, camera, 16.0f / 9, ClipDepth::ZeroToOne);
    check(cascades.count == 4 && cascades.tileSize > 0, "the sun gets four cascades");
    bool rising = true;
    for (int i = 1; i < cascades.count; ++i) rising = rising && cascades.splits[i] > cascades.splits[i - 1] && cascades.texelWorld[i] >= cascades.texelWorld[i - 1];
    check(rising, "cascades grow with distance");
    check(std::abs(cascades.splits[cascades.count - 1] - std::min(camera.farPlane, cascadeDistance(environment, settings, camera))) < 1e-2f,
          "the last cascade ends at the shadow distance");
    bool covered = true;
    for (float d : {1.0f, 5.0f, 20.0f, 60.0f, 150.0f}) {
        if (d > cascades.splits[cascades.count - 1]) continue;
        Vec3 p = camera.position + camera.forward() * d;
        int i = 0;
        while (i < cascades.count - 1 && d > cascades.splits[i]) ++i;
        Vec3 q = cascades.matrices[i].transformPoint(p);
        covered = covered && std::abs(q.x) <= 1 && std::abs(q.y) <= 1 && q.z >= 0 && q.z <= 1;
    }
    check(covered, "each cascade covers its slice of the view");
    Camera moved = camera;
    moved.position = moved.position + Vec3{0.001f, 0, 0};
    moved.target = moved.target + Vec3{0.001f, 0, 0};
    Cascades again = cascadesFor(environment, settings, moved, 16.0f / 9, ClipDepth::ZeroToOne);
    float shift = std::abs(again.matrices[0].m[12] - cascades.matrices[0].m[12]) * static_cast<float>(cascades.tileSize) * 0.5f;
    check(std::abs(shift - std::round(shift)) < 0.02f, "cascades move in whole texels");
    check(cascades.tileSize == environment.shadows.size / 2, "a cascade tile is half the shadow size, so the atlas matches it");
    check(cascadeDrift(cascades, cascades, 0) == 0, "an unmoved cascade has no drift");
    Camera far = camera;
    far.position = far.position + Vec3{30, 0, 0};
    far.target = far.target + Vec3{30, 0, 0};
    Cascades moved30 = cascadesFor(environment, settings, far, 16.0f / 9, ClipDepth::ZeroToOne);
    check(cascadeDrift(cascades, moved30, 0) > 0.04f, "a cascade left behind by the camera drifts");
    Cascades shown = cascades;
    adoptCascade(shown, moved30, 0);
    check(cascadeDrift(shown, moved30, 0) == 0 && cascadeDrift(shown, cascades, 1) == 0, "adopting one cascade leaves the others as they were drawn");
    Environment turned = environment;
    turned.sun.azimuth += 0.05f;
    Cascades swung = cascadesFor(turned, settings, camera, 16.0f / 9, ClipDepth::ZeroToOne);
    check(cascadeDrift(cascades, swung, 3) > 0.04f, "a turning sun makes every cascade drift");
    settings.enabled = false;
    check(cascadesFor(environment, settings, camera, 16.0f / 9, ClipDepth::ZeroToOne).count == 0, "cascades can be turned off");

    auto edge = [](float x) { return x < 0.37f ? 0.0f : 1.0f; };
    Vec3 settledColour{0, 0, 0};
    std::vector<float> resolved, raw;
    for (int frame = 0; frame < 96; ++frame) {
        Vec2 j = jitterFor(frame);
        Vec3 n[9];
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                float v = edge(0.5f + j.x + static_cast<float>(dx));
                n[(dy + 1) * 3 + dx + 1] = {v, v, v};
            }
        settledColour = taaResolve(settledColour, n, 0.1f, frame > 0);
        if (frame >= 64) {
            resolved.push_back(settledColour.x);
            raw.push_back(n[4].x);
        }
    }
    auto spread = [](const std::vector<float> &v) {
        float mean = 0, square = 0;
        for (float x : v) {
            mean += x;
            square += x * x;
        }
        mean /= static_cast<float>(v.size());
        return std::pair<float, float>{mean, std::sqrt(std::max(square / static_cast<float>(v.size()) - mean * mean, 0.0f))};
    };
    auto [settled, shimmer] = spread(resolved);
    auto [rawMean, rawShimmer] = spread(raw);
    check(rawShimmer > 0.3f, "jittered samples of an edge flicker");
    check(shimmer < 0.05f, "temporal anti-aliasing settles a still edge without shimmer");
    check(std::abs(settled - 0.625f) < 0.05f && std::abs(rawMean - 0.625f) < 0.01f, "the settled edge pixel shows how much of it is covered");
    Vec3 steady[9];
    for (Vec3 &b : steady) b = {0.2f, 0.2f, 0.2f};
    Vec3 kept = taaResolve({8, 8, 8}, steady, 0.1f, true);
    check(kept.x < 0.3f, "history far outside the neighbourhood is clipped, so moving things leave no ghost");
    Vec3 fresh = taaResolve({8, 8, 8}, steady, 0.1f, false);
    check(std::abs(fresh.x - 0.2f) < 1e-5f, "without history the current picture is shown");

    Exposure exposure;
    exposure.automatic = true;
    float dim = exposureFor(0.01f, exposure, 1), bright = exposureFor(1.0f, exposure, 1);
    check(dim > bright && dim > 0 && bright > 0, "automatic exposure brightens dark pictures");
    check(std::abs(exposureFor(0.5f, Exposure{}, 1.5f) - 1.5f) < 1e-5f, "manual exposure is kept");
    Filmic filmic;
    Vec3 black = filmicCurve({0, 0, 0}, filmic), mid = filmicCurve({0.18f, 0.18f, 0.18f}, filmic), hot = filmicCurve({50, 50, 50}, filmic);
    check(black.x < 0.01f && mid.x > 0.1f && mid.x < 0.6f && hot.x <= 1.0001f && hot.x > 0.95f, "the filmic curve maps black, grey and highlights");

    float frame[kFrameFloats] = {};
    RenderingView view;
    view.camera = camera;
    view.width = 1920;
    view.height = 1080;
    LightList none;
    none.build(camera, 16.0f / 9, ClusterSettings{}, LocalShadowSettings{}, ClipDepth::ZeroToOne);
    FrameHistory history;
    frame[0] = 7;
    packRendering(view, environment, Rendering{}, cascades, none, history, frame);
    check(frame[0] == 7, "without jitter the view matrix is left alone");
    history.jitter = {0.25f, -0.25f};
    packRendering(view, environment, Rendering{}, cascades, none, history, frame);
    check(frame[0] != 7, "jitter moves the view matrix");
}

}

int main() {
    textures();
    surfaces();
    lights();
    rendering();
    return numen::testing::finish("render.surfaces");
}
