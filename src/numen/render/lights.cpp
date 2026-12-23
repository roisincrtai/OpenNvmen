#include "lights.hpp"

#include <algorithm>
#include <cmath>

namespace numen::render {

namespace {

float largest(Vec3 v) { return std::max(v.x, std::max(v.y, v.z)); }

void put(std::vector<float> &out, float x, float y, float z, float w) {
    out.push_back(x);
    out.push_back(y);
    out.push_back(z);
    out.push_back(w);
}

Vec3 unitOr(Vec3 v, Vec3 fallback) {
    float l = length(v);
    return l > 1e-6f ? v / l : fallback;
}

LightShape shapeOf(const scene::Light &light) {
    switch (light.kind) {
    case scene::LightKind::Spot: return LightShape::Spot;
    case scene::LightKind::Area: return light.shape == scene::AreaShape::Disc ? LightShape::Disc : LightShape::Rectangle;
    default: return LightShape::Point;
    }
}

int sliceOf(float depth, float nearDepth, float farDepth, int slices) {
    if (depth <= nearDepth) return 0;
    float t = std::log(depth / nearDepth) / std::log(farDepth / nearDepth);
    return std::clamp(static_cast<int>(std::floor(t * static_cast<float>(slices))), 0, slices - 1);
}

int cellOf(float ndc, int cells) { return std::clamp(static_cast<int>(std::floor((ndc * 0.5f + 0.5f) * static_cast<float>(cells))), 0, cells - 1); }

}

float effectiveRange(const scene::Light &light) {
    if (std::isfinite(light.range) && light.range > 0) return light.range;
    float power = largest(light.colour) * std::max(light.intensity, 0.0f);
    if (light.kind == scene::LightKind::Area) power *= std::max(light.area(), 1e-4f);
    return std::clamp(std::sqrt(power / 0.0005f), 0.1f, 10000.0f);
}

Vec3 blackbody(float kelvin) {
    float t = std::clamp(kelvin, 1000.0f, 40000.0f);
    double x = 0, y = 0, z = 0;
    for (int nm = 380; nm <= 780; nm += 5) {
        double l = nm * 1e-9;
        double planck = 1 / (l * l * l * l * l * (std::exp(1.4387769e-2 / (l * t)) - 1));
        double a = nm;
        auto g = [](double v, double mu, double s1, double s2) { double d = (v - mu) / (v < mu ? s1 : s2); return std::exp(-0.5 * d * d); };
        double xb = 1.056 * g(a, 599.8, 37.9, 31.0) + 0.362 * g(a, 442.0, 16.0, 26.7) - 0.065 * g(a, 501.1, 20.4, 26.2);
        double yb = 0.821 * g(a, 568.8, 46.9, 40.5) + 0.286 * g(a, 530.9, 16.3, 31.1);
        double zb = 1.217 * g(a, 437.0, 11.8, 36.0) + 0.681 * g(a, 459.0, 26.0, 13.8);
        x += planck * xb;
        y += planck * yb;
        z += planck * zb;
    }
    double r = 3.2404542 * x - 1.5371385 * y - 0.4985314 * z;
    double gr = -0.9692660 * x + 1.8760108 * y + 0.0415560 * z;
    double b = 0.0556434 * x - 0.2040259 * y + 1.0572252 * z;
    double top = std::max(r, std::max(gr, b));
    if (top <= 0) return {1, 1, 1};
    return {static_cast<float>(std::max(r, 0.0) / top), static_cast<float>(std::max(gr, 0.0) / top), static_cast<float>(std::max(b, 0.0) / top)};
}

int cubeFace(Vec3 d) {
    float ax = std::fabs(d.x), ay = std::fabs(d.y), az = std::fabs(d.z);
    if (ax >= ay && ax >= az) return d.x >= 0 ? 0 : 1;
    if (ay >= az) return d.y >= 0 ? 2 : 3;
    return d.z >= 0 ? 4 : 5;
}

Mat4 faceView(Vec3 eye, int face) {
    static const Vec3 axes[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const Vec3 ups[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
    int f = std::clamp(face, 0, 5);
    return Mat4::lookAt(eye, eye + axes[f], ups[f]);
}

Mat4 faceViewProjection(Vec3 eye, int face, float nearPlane, float farPlane, ClipDepth depth) {
    float fov = 2 * std::atan(1.04f);
    return Mat4::perspective(fov, 1, nearPlane, farPlane, depth) * faceView(eye, face);
}

void LightList::clear() {
    lights_.clear();
    data_.clear();
    ranges_.clear();
    indices_.clear();
    tiles_.clear();
    shadowData_.clear();
}

int LightList::add(const scene::Light &light, Vec3 position, Vec3 direction, Vec3 right) {
    if (static_cast<int>(lights_.size()) >= kMaxLights || light.kind == scene::LightKind::Directional) return -1;
    Placed p;
    p.light = light;
    p.position = position;
    p.direction = unitOr(direction, {0, -1, 0});
    Vec3 side = right - p.direction * dot(right, p.direction);
    p.right = unitOr(side, std::fabs(p.direction.x) < 0.9f ? normalize(cross(p.direction, Vec3{1, 0, 0})) : normalize(cross(p.direction, Vec3{0, 1, 0})));
    p.range = effectiveRange(light);
    lights_.push_back(p);
    return static_cast<int>(lights_.size()) - 1;
}

int LightList::clusterAt(Vec3 viewPoint, float tanHalfX, float tanHalfY) const {
    float z = std::max(viewPoint.z, 1e-4f);
    int column = cellOf(viewPoint.x / (z * tanHalfX), columns_);
    int row = cellOf(viewPoint.y / (z * tanHalfY), rows_);
    int slice = sliceOf(viewPoint.z, near_, far_, slices_);
    return (slice * rows_ + row) * columns_ + column;
}

std::vector<int> LightList::lightsIn(int cluster) const {
    std::vector<int> out;
    if (cluster < 0 || static_cast<std::size_t>(cluster) >= clusterCount()) return out;
    std::uint32_t offset = ranges_[static_cast<std::size_t>(cluster) * 2], count = ranges_[static_cast<std::size_t>(cluster) * 2 + 1];
    for (std::uint32_t i = 0; i < count; ++i) out.push_back(static_cast<int>(indices_[offset + i]));
    return out;
}

void LightList::build(const Camera &camera, float aspect, const ClusterSettings &clusters, const LocalShadowSettings &shadows, ClipDepth depth) {
    columns_ = std::max(clusters.columns, 1);
    rows_ = std::max(clusters.rows, 1);
    slices_ = std::max(clusters.slices, 1);
    near_ = std::max(camera.nearPlane, 0.01f);
    far_ = clusters.reach > near_ ? clusters.reach : std::max(std::min(camera.farPlane, 2000.0f), near_ * 2);
    Vec3 eye = camera.position, forward = camera.forward(), right = camera.right(), up = camera.trueUp();
    float tanY = std::tan(camera.verticalFov * 0.5f), tanX = tanY * aspect;

    tiles_.clear();
    shadowData_.clear();
    atlas_ = 0;
    for (Placed &p : lights_) p.shadow = -1;
    if (shadows.enabled && shadows.tileSize > 0 && shadows.atlasSize >= shadows.tileSize) {
        int perRow = shadows.atlasSize / shadows.tileSize;
        int free = perRow * perRow;
        std::vector<std::pair<float, int>> order;
        for (std::size_t i = 0; i < lights_.size(); ++i) {
            const Placed &p = lights_[i];
            if (!p.light.castsShadows || p.light.kind == scene::LightKind::Area) continue;
            float away = std::max(length(p.position - eye) - p.range, 1.0f);
            order.push_back({largest(p.light.colour) * p.light.intensity / (away * away), static_cast<int>(i)});
        }
        std::stable_sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        float texel = 1.0f / static_cast<float>(shadows.atlasSize);
        float extent = static_cast<float>(shadows.tileSize) * texel;
        auto rect = [&](int t) {
            return Vec4{static_cast<float>(t % perRow) * extent, static_cast<float>(t / perRow) * extent, extent, texel};
        };
        for (const auto &[score, index] : order) {
            Placed &p = lights_[static_cast<std::size_t>(index)];
            int need = p.light.kind == scene::LightKind::Point ? 6 : 1;
            if (static_cast<int>(tiles_.size()) + need > free) continue;
            p.shadow = static_cast<int>(tiles_.size());
            float farPlane = std::max(p.range, shadows.nearPlane * 4);
            if (need == 6) {
                for (int face = 0; face < 6; ++face) {
                    ShadowTile t;
                    t.light = index;
                    t.face = face;
                    t.matrix = faceViewProjection(p.position, face, shadows.nearPlane, farPlane, depth);
                    t.rect = rect(static_cast<int>(tiles_.size()));
                    t.eye = p.position;
                    t.farPlane = farPlane;
                    tiles_.push_back(t);
                }
            } else {
                ShadowTile t;
                t.light = index;
                float cone = std::clamp(p.light.outerConeAngle, 0.01f, 1.5f);
                Vec3 upward = std::fabs(p.direction.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
                t.matrix = Mat4::perspective(cone * 2 + 0.04f, 1, shadows.nearPlane, farPlane, depth) * Mat4::lookAt(p.position, p.position + p.direction, upward);
                t.rect = rect(static_cast<int>(tiles_.size()));
                t.eye = p.position;
                t.farPlane = farPlane;
                tiles_.push_back(t);
            }
        }
        if (!tiles_.empty()) atlas_ = shadows.atlasSize;
        for (const ShadowTile &t : tiles_) {
            for (float v : t.matrix.m) shadowData_.push_back(v);
            put(shadowData_, t.rect.x, t.rect.y, t.rect.z, t.rect.w);
        }
    }

    data_.clear();
    for (const Placed &p : lights_) {
        Vec3 radiance = p.light.colour * std::max(p.light.intensity, 0.0f);
        bool finite = std::isfinite(p.light.range) && p.light.range > 0;
        put(data_, p.position.x, p.position.y, p.position.z, p.range * (finite ? 1.0f : -1.0f));
        put(data_, radiance.x, radiance.y, radiance.z, static_cast<float>(shapeOf(p.light)));
        put(data_, p.direction.x, p.direction.y, p.direction.z, std::cos(p.light.outerConeAngle));
        put(data_, p.right.x, p.right.y, p.right.z, std::cos(p.light.innerConeAngle));
        put(data_, p.light.size.x, p.light.size.y, p.light.twoSided ? 1.0f : 0.0f, static_cast<float>(p.shadow));
    }
    if (data_.empty()) put(data_, 0, 0, 0, 0);

    std::size_t cells = static_cast<std::size_t>(columns_ * rows_ * slices_);
    std::vector<std::vector<std::uint32_t>> lists(cells);
    for (std::size_t i = 0; i < lights_.size(); ++i) {
        const Placed &p = lights_[i];
        Vec3 d = p.position - eye;
        Vec3 v{dot(d, right), dot(d, up), dot(d, forward)};
        float r = p.range;
        if (p.light.kind == scene::LightKind::Area) r += std::max(p.light.size.x, p.light.size.y) * 0.5f;
        if (v.z + r < near_) continue;
        float zLow = std::max(v.z - r, near_), zHigh = std::max(v.z + r, near_);
        int c0 = 0, c1 = columns_ - 1, r0 = 0, r1 = rows_ - 1;
        if (v.z - r > near_) {
            float xs[4] = {(v.x - r) / (zLow * tanX), (v.x - r) / (zHigh * tanX), (v.x + r) / (zLow * tanX), (v.x + r) / (zHigh * tanX)};
            float ys[4] = {(v.y - r) / (zLow * tanY), (v.y - r) / (zHigh * tanY), (v.y + r) / (zLow * tanY), (v.y + r) / (zHigh * tanY)};
            float xl = std::min(xs[0], xs[1]), xh = std::max(xs[2], xs[3]), yl = std::min(ys[0], ys[1]), yh = std::max(ys[2], ys[3]);
            if (xl > 1 || xh < -1 || yl > 1 || yh < -1) continue;
            c0 = cellOf(xl, columns_);
            c1 = cellOf(xh, columns_);
            r0 = cellOf(yl, rows_);
            r1 = cellOf(yh, rows_);
        }
        int s0 = sliceOf(zLow, near_, far_, slices_), s1 = sliceOf(zHigh, near_, far_, slices_);
        for (int s = s0; s <= s1; ++s)
            for (int row = r0; row <= r1; ++row)
                for (int column = c0; column <= c1; ++column) {
                    auto &list = lists[static_cast<std::size_t>((s * rows_ + row) * columns_ + column)];
                    if (static_cast<int>(list.size()) < kMaxLightsPerCluster) list.push_back(static_cast<std::uint32_t>(i));
                }
    }
    ranges_.assign(cells * 2, 0);
    indices_.clear();
    for (std::size_t c = 0; c < cells; ++c) {
        ranges_[c * 2] = static_cast<std::uint32_t>(indices_.size());
        ranges_[c * 2 + 1] = static_cast<std::uint32_t>(lists[c].size());
        indices_.insert(indices_.end(), lists[c].begin(), lists[c].end());
    }
    if (indices_.empty()) indices_.push_back(0);
}

}
