#include "processor.hpp"

#include "workers.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>

#include "shaders/prelude.hpp"

namespace numen::light::kernel {

thread_local std::uint64_t rayCount = 0;

#include "shaders/layout.shade"
#include "shaders/common.shade"
#include "shaders/trace.shade"

FN Hit traceMasked(Scene s, float3 o, float3 d, float tMax, int mask) {
    ++rayCount;
    return walkClosest(s, o, d, tMax, mask);
}

FN bool traceAnyMasked(Scene s, float3 o, float3 d, float tMax, int mask) {
    ++rayCount;
    return walkAny(s, o, d, tMax, mask);
}

FN Hit traceClosest(Scene s, float3 o, float3 d, float tMax) { return traceMasked(s, o, d, tMax, MASK_ALL); }
FN bool traceAny(Scene s, float3 o, float3 d, float tMax) { return traceAnyMasked(s, o, d, tMax, MASK_ALL); }

#include "shaders/path.shade"
#include "shaders/denoise.shade"
#include "shaders/tracing.shade"

}

namespace numen::light {

namespace {

using namespace kernel;

const float4 *cast(const std::vector<Vec4> &v) {
    static const Vec4 empty[1] = {};
    return reinterpret_cast<const float4 *>(v.empty() ? empty : v.data());
}

Scene sceneOf(const Packed &p) {
    return {cast(p.nodes), cast(p.triangles), cast(p.normals), cast(p.instances), cast(p.materials), cast(p.lights), cast(p.frame), cast(p.locals), cast(p.openness)};
}

float3 f3(Vec3 v) { return {v.x, v.y, v.z}; }
Vec3 v3(float3 v) { return {v.x, v.y, v.z}; }
Vec4 v4(float4 v) { return {v.x, v.y, v.z, v.w}; }
Vec4 v4(float3 v, float w) { return {v.x, v.y, v.z, w}; }
Image imageOf(const std::vector<Vec4> &v, int width, int height) { return {cast(v), width, height}; }

TraceHit toTrace(const Hit &h) {
    TraceHit out;
    if (h.triangle < 0) return out;
    out.t = h.t;
    out.triangle = h.triangle;
    out.instance = h.instance;
    out.u = h.u;
    out.v = h.v;
    return out;
}

template <typename Body> void eachRow(int height, const Body &body) {
    Workers::shared().run(static_cast<std::size_t>(height), 1, [&](std::size_t from, std::size_t to) {
        for (std::size_t y = from; y < to; ++y) body(static_cast<int>(y));
    });
}

std::atomic<std::uint64_t> counted{0};

Surface surfaceOf(const Material &m) {
    Surface s;
    s.colour = f3(m.colour);
    s.roughness = m.roughness;
    s.emission = f3(m.emission);
    s.metallic = m.metallic;
    s.transmission = m.transmission;
    s.ior = m.ior;
    s.caustics = m.caustics;
    s.specular = m.specular;
    return s;
}

}

TraceHit closestHit(const Packed &packed, const Ray &ray, float tMax) {
    return toTrace(walkClosest(sceneOf(packed), f3(ray.origin), f3(ray.direction), std::min(tMax, BIG), MASK_ALL));
}

bool anyHit(const Packed &packed, const Ray &ray, float tMax) {
    return walkAny(sceneOf(packed), f3(ray.origin), f3(ray.direction), std::min(tMax, BIG), MASK_ALL);
}

void traceRays(const Packed &packed, std::span<const Ray> rays, std::span<TraceHit> hits, bool any) {
    Scene s = sceneOf(packed);
    Workers::shared().run(rays.size(), 256, [&](std::size_t from, std::size_t to) {
        for (std::size_t i = from; i < to; ++i) {
            if (any) {
                bool blocked = walkAny(s, f3(rays[i].origin), f3(rays[i].direction), BIG, MASK_ALL);
                hits[i] = TraceHit{};
                if (blocked) hits[i].triangle = 0;
            } else {
                hits[i] = toTrace(walkClosest(s, f3(rays[i].origin), f3(rays[i].direction), BIG, MASK_ALL));
            }
        }
    });
}

void GuideBuffers::resize(std::size_t count) {
    position.assign(count, {});
    normal.assign(count, {});
    motion.assign(count, {});
    modulation.assign(count, {});
}

void Denoiser::reset() { history_ = false; }

void Denoiser::run(int width, int height, const std::vector<Vec4> &beauty, const GuideBuffers &guides) {
    std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (width != width_ || height != height_ || colour_.size() != count) {
        width_ = width;
        height_ = height;
        colour_.assign(count, {});
        moments_.assign(count, {});
        previousPosition_.assign(count, {});
        previousNormal_.assign(count, {});
        history_ = false;
    }
    std::vector<Vec4> colour(count), moments(count), work(count), next(count);
    int2 size(width, height);
    Image b = imageOf(beauty, width, height), g0 = imageOf(guides.position, width, height), g1 = imageOf(guides.normal, width, height),
          g2 = imageOf(guides.motion, width, height), g3 = imageOf(guides.modulation, width, height);
    Image pg0 = imageOf(previousPosition_, width, height), pg1 = imageOf(previousNormal_, width, height);
    Image hc = imageOf(colour_, width, height), hm = imageOf(moments_, width, height);
    bool useHistory = history_;
    float alpha = alphaMin;
    eachRow(height, [&](int y) {
        for (int x = 0; x < width; ++x) {
            Temporal t = temporalPass(b, g0, g1, g2, g3, pg0, pg1, hc, hm, int2(x, y), size, useHistory, alpha);
            colour[static_cast<std::size_t>(y) * width + x] = v4(t.colour);
            moments[static_cast<std::size_t>(y) * width + x] = v4(t.moments);
        }
    });
    Image ci = imageOf(colour, width, height), mi = imageOf(moments, width, height);
    eachRow(height, [&](int y) {
        for (int x = 0; x < width; ++x) work[static_cast<std::size_t>(y) * width + x] = v4(variancePass(ci, mi, g0, g1, int2(x, y), size));
    });
    for (int i = 0; i < iterations; ++i) {
        Image wi = imageOf(work, width, height);
        int spacing = 1 << i;
        eachRow(height, [&](int y) {
            for (int x = 0; x < width; ++x) next[static_cast<std::size_t>(y) * width + x] = v4(atrousPass(wi, g0, g1, int2(x, y), size, spacing));
        });
        std::swap(work, next);
        if (i == 0) {
            for (std::size_t k = 0; k < count; ++k) colour_[k] = {work[k].x, work[k].y, work[k].z, colour[k].w};
            moments_ = moments;
        }
    }
    if (iterations == 0) {
        colour_ = colour;
        moments_ = moments;
    }
    previousPosition_ = guides.position;
    previousNormal_ = guides.normal;
    history_ = true;
    filtered_ = work;
}

std::vector<Vec4> Denoiser::result(const GuideBuffers &guides) const {
    std::vector<Vec4> out(filtered_.size());
    for (std::size_t k = 0; k < out.size(); ++k) {
        const Vec4 &m = guides.modulation[k];
        out[k] = {filtered_[k].x * std::max(m.x, 1e-3f), filtered_[k].y * std::max(m.y, 1e-3f), filtered_[k].z * std::max(m.z, 1e-3f), 1};
    }
    return out;
}

void Processor::reset() {
    sum_.clear();
    denoiser_.reset();
}

void Processor::render(const World &world) {
    auto started = std::chrono::steady_clock::now();
    const Packed &packed = world.packed();
    Scene s = sceneOf(packed);
    int width = static_cast<int>(packed.frame[F_CAMERA_RIGHT].w);
    int height = static_cast<int>(packed.frame[F_CAMERA_UP].w);
    std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (width != width_ || height != height_ || sum_.size() != count) {
        width_ = width;
        height_ = height;
        sum_.assign(count, {});
        beauty_.assign(count, {});
        output_.assign(count, {});
        guides_.resize(count);
        denoiser_.reset();
    }
    int mode = static_cast<int>(packed.frame[F_CONTROL].z);
    std::uint32_t frameIndex = static_cast<std::uint32_t>(packed.frame[F_SAMPLING].x);
    accumulated_ = frameIndex + 1;
    counted = 0;
    eachRow(height, [&](int y) {
        rayCount = 0;
        for (int x = 0; x < width; ++x) {
            std::size_t k = static_cast<std::size_t>(y) * width + x;
            int2 pixel(x, y);
            Guide g = primaryGuide(s, pixel, mode == MODE_PATH);
            guides_.position[k] = v4(g.position);
            guides_.normal[k] = v4(g.normal);
            guides_.motion[k] = v4(g.motion);
            guides_.modulation[k] = v4(g.modulation);
            if (mode == MODE_PATH) {
                float3 l = pathPixel(s, pixel, frameIndex);
                Vec4 add = v4(l, 1);
                sum_[k] = frameIndex == 0 ? add : Vec4{sum_[k].x + add.x, sum_[k].y + add.y, sum_[k].z + add.z, 1};
                float n = static_cast<float>(frameIndex + 1);
                beauty_[k] = {sum_[k].x / n, sum_[k].y / n, sum_[k].z / n, 1};
            } else if (mode == MODE_HYBRID) {
                beauty_[k] = v4(hybridPixel(s, g, pixel, frameIndex + static_cast<std::uint32_t>(packed.frame[F_PROGRESS].z)), 1);
            } else {
                beauty_[k] = v4(rasterPixel(s, g, pixel, sunRayVisibility(s, g)), 1);
            }
        }
        counted += rayCount;
    });
    rays_ = counted;
    bool denoise = packed.frame[F_DENOISE].x > 0.5f && mode != MODE_RASTER &&
                   (mode == MODE_HYBRID || static_cast<float>(frameIndex + 1) < packed.frame[F_DENOISE].y);
    if (denoise) {
        denoiser_.run(width, height, beauty_, guides_);
        output_ = denoiser_.result(guides_);
    } else {
        if (mode == MODE_RASTER) denoiser_.reset();
        output_ = beauty_;
    }
    milliseconds_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

std::vector<std::uint8_t> Processor::display(float exposure) const {
    std::vector<std::uint8_t> out(output_.size() * 4);
    for (std::size_t k = 0; k < output_.size(); ++k) {
        float4 c = displayColour(float3(output_[k].x, output_[k].y, output_[k].z), exposure);
        out[4 * k] = static_cast<std::uint8_t>(std::lround(sat(c.x) * 255.0f));
        out[4 * k + 1] = static_cast<std::uint8_t>(std::lround(sat(c.y) * 255.0f));
        out[4 * k + 2] = static_cast<std::uint8_t>(std::lround(sat(c.z) * 255.0f));
        out[4 * k + 3] = 255;
    }
    return out;
}

TraceSample traceSample(const World &world, int x, int y, std::uint32_t frame) {
    const Packed &p = world.packed();
    Scene s = sceneOf(p);
    static const std::vector<Vec4> probes(static_cast<std::size_t>(kProbeTexels) * kProbeCount, Vec4{0, 0, 0, 0});
    Image cache = imageOf(probes, kProbeTexels, kProbeCount);
    Guide g = primaryGuide(s, int2(x, y), false);
    Traced t = tracePixel(s, g, int2(x, y), frame, cache);
    float3 indirect = xyz(t.indirect);
    if (t.indirectMiss.w > 0.0f) indirect += skyRadiance(s, xyz(t.indirectMiss)) * t.indirectMiss.w;
    float3 reflection = xyz(t.reflection);
    if (t.reflectionMiss.w > 0.0f) reflection += skyRadiance(s, xyz(t.reflectionMiss)) * t.reflectionMiss.w;
    TraceSample out;
    out.shade = v4(t.shade);
    out.indirect = v4(indirect, 1.0f);
    out.reflection = v4(reflection, 1.0f);
    out.weights = v4(t.weights);
    out.surface = g.position.w >= 0.0f;
    return out;
}

namespace sampling {

Vec3 cosine(float u1, float u2) { return v3(sampleCosine(float2(u1, u2))); }
Vec3 ggxVisible(Vec3 view, float alpha, float u1, float u2) { return v3(sampleGgxVndf(f3(view), alpha, float2(u1, u2))); }
float ggxPdf(Vec3 view, Vec3 light, float alpha) { return ggxReflectionPdf(f3(view), f3(light), alpha); }
float ggxDistribution(float cosHalf, float alpha) { return ggxD(cosHalf, alpha); }
float fresnel(float cosIncident, float eta) { return fresnelDielectric(cosIncident, eta); }

std::pair<float, float> sobol(std::uint32_t index, std::uint32_t seed, std::uint32_t dimension) {
    float2 r = sobolPair(index, seed, dimension);
    return {r.x, r.y};
}

Vec3 evalBsdf(const Material &material, Vec3 view, Vec3 light, float &pdf) {
    return v3(evalOpaque(surfaceOf(material), f3(view), f3(light), pdf));
}

bool sampleBsdf(const Material &material, Vec3 view, float u0, float u1, float u2, float u3, Vec3 &light, Vec3 &weight, float &pdf) {
    float3 l, w;
    bool ok = sampleOpaque(surfaceOf(material), f3(view), float2(u0, u1), float2(u2, u3), l, w, pdf);
    light = v3(l);
    weight = v3(w);
    return ok;
}

}


std::vector<float> measureOpenness(const World &world, int m, int rays, int instances) {
    Scene s = sceneOf(world.packed());
    const Mesh &mesh = world.mesh(m);
    std::vector<Mat4> transforms;
    for (int i = 0; i < world.instanceCount() && static_cast<int>(transforms.size()) < instances; ++i)
        if (world.meshOfInstance(i) == m) transforms.push_back(world.transform(i));
    std::vector<float> open(mesh.positions.size(), 1.0f);
    if (transforms.empty() || rays < 1) return open;
    Workers::shared().run(mesh.positions.size(), 64, [&](std::size_t from, std::size_t to) {
        for (std::size_t v = from; v < to; ++v) {
            float escaped = 0;
            for (const Mat4 &t : transforms) {
                float3 n = normalizeOr(f3(t.transformDirection(mesh.normals[v])), float3(0.0f, 1.0f, 0.0f));
                float3 tangent;
                float3 bitangent;
                basis(n, tangent, bitangent);
                float3 origin = offsetRay(f3(t.transformPoint(mesh.positions[v])), n);
                for (int r = 0; r < rays; ++r) {
                    float2 u = float2((static_cast<float>(r) + 0.5f) / static_cast<float>(rays),
                                      static_cast<float>(reverseBits(static_cast<uint>(r) + static_cast<uint>(v) * 7919u)) * 2.3283064e-10f);
                    if (!walkAny(s, origin, toWorld(sampleCosine(u), tangent, bitangent, n), BIG, MASK_SOLID)) escaped += 1;
                }
            }
            open[v] = escaped / static_cast<float>(rays * static_cast<int>(transforms.size()));
        }
    });
    return open;
}

void bakeOpenness(World &world, int rays, int instances) {
    world.commit();
    std::vector<std::vector<float>> found;
    for (int m = 0; m < world.meshCount(); ++m) found.push_back(measureOpenness(world, m, rays, instances));
    for (int m = 0; m < world.meshCount(); ++m) world.setOpenness(m, found[static_cast<std::size_t>(m)]);
    world.commit();
}

}
