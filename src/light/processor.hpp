#pragma once

#include "world.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace numen::light {

struct TraceHit {
    float t = INFINITY;
    int triangle = -1;
    int instance = -1;
    float u = 0;
    float v = 0;

    bool hit() const { return triangle >= 0; }
};

TraceHit closestHit(const Packed &packed, const Ray &ray, float tMax = INFINITY);
bool anyHit(const Packed &packed, const Ray &ray, float tMax = INFINITY);
void traceRays(const Packed &packed, std::span<const Ray> rays, std::span<TraceHit> hits, bool any = false);

struct GuideBuffers {
    std::vector<Vec4> position;
    std::vector<Vec4> normal;
    std::vector<Vec4> motion;
    std::vector<Vec4> modulation;

    void resize(std::size_t count);
};

class Denoiser {
public:
    int iterations = 5;
    float alphaMin = 0.2f;

    void reset();
    void run(int width, int height, const std::vector<Vec4> &beauty, const GuideBuffers &guides);
    const std::vector<Vec4> &filtered() const { return filtered_; }
    std::vector<Vec4> result(const GuideBuffers &guides) const;

private:
    int width_ = 0, height_ = 0;
    bool history_ = false;
    std::vector<Vec4> colour_, moments_, previousPosition_, previousNormal_, filtered_;
};

class Processor {
public:
    void render(const World &world);
    void reset();

    int width() const { return width_; }
    int height() const { return height_; }
    const std::vector<Vec4> &beauty() const { return beauty_; }
    const std::vector<Vec4> &output() const { return output_; }
    const GuideBuffers &guides() const { return guides_; }
    std::vector<std::uint8_t> display(float exposure) const;
    std::uint64_t rays() const { return rays_; }
    double milliseconds() const { return milliseconds_; }
    std::uint32_t accumulated() const { return accumulated_; }

private:
    int width_ = 0, height_ = 0;
    std::vector<Vec4> sum_, beauty_, output_;
    GuideBuffers guides_;
    Denoiser denoiser_;
    std::uint64_t rays_ = 0;
    double milliseconds_ = 0;
    std::uint32_t accumulated_ = 0;
};

struct TraceSample {
    Vec4 shade{1, 1, 1, 1};
    Vec4 indirect{0, 0, 0, 0};
    Vec4 reflection{0, 0, 0, 0};
    Vec4 weights{0, 0, 0, 0};
    bool surface = false;
};

TraceSample traceSample(const World &world, int x, int y, std::uint32_t frame);
std::vector<float> measureOpenness(const World &world, int mesh, int rays = 32, int instances = 4);
void bakeOpenness(World &world, int rays = 32, int instances = 4);

namespace sampling {
Vec3 cosine(float u1, float u2);
Vec3 ggxVisible(Vec3 view, float alpha, float u1, float u2);
float ggxPdf(Vec3 view, Vec3 light, float alpha);
float ggxDistribution(float cosHalf, float alpha);
float fresnel(float cosIncident, float eta);
std::pair<float, float> sobol(std::uint32_t index, std::uint32_t seed, std::uint32_t dimension);
Vec3 evalBsdf(const Material &material, Vec3 view, Vec3 light, float &pdf);
bool sampleBsdf(const Material &material, Vec3 view, float u0, float u1, float u2, float u3, Vec3 &light, Vec3 &weight, float &pdf);
}

}
