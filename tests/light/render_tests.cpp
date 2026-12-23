#include "../check.hpp"
#include "light/processor.hpp"
#include "light/scenes.hpp"
#include "light/workers.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>

using namespace numen;
using namespace numen::light;
using numen::testing::check;

namespace {

double since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

Vec3 meanOf(const std::vector<Vec4> &image) {
    double r = 0, g = 0, b = 0;
    for (const auto &p : image) {
        r += p.x;
        g += p.y;
        b += p.z;
    }
    double n = static_cast<double>(image.size());
    return {static_cast<float>(r / n), static_cast<float>(g / n), static_cast<float>(b / n)};
}

void furnaceSky(World &world) {
    world.sky.zenith = world.sky.horizon = world.sky.ground = {1, 1, 1};
    world.sky.intensity = 1;
    world.sun.intensity = 0;
}

double render(World &world, int samples, int width = 24, int height = 24) {
    world.settings.mode = Mode::Path;
    world.settings.width = width;
    world.settings.height = height;
    world.settings.samplesPerFrame = samples;
    world.settings.maxBounces = 64;
    world.settings.denoise = false;
    world.commit();
    Processor processor;
    processor.render(world);
    Vec3 m = meanOf(processor.beauty());
    return (m.x + m.y + m.z) / 3;
}

World furnaceBox(const Material &material) {
    World world;
    int m = world.addMaterial(material);
    auto u = static_cast<std::uint32_t>(m);
    Mesh room;
    append(room, quadMesh({-1, 0, 1}, {2, 0, 0}, {0, 0, -2}, u));
    append(room, quadMesh({-1, 2, -1}, {2, 0, 0}, {0, 0, 2}, u));
    append(room, quadMesh({-1, 0, -1}, {2, 0, 0}, {0, 2, 0}, u));
    append(room, quadMesh({-1, 0, 1}, {0, 0, -2}, {0, 2, 0}, u));
    append(room, quadMesh({1, 0, -1}, {0, 0, 2}, {0, 2, 0}, u));
    append(room, boxMesh({-0.4f, 0, -0.4f}, {0.4f, 0.8f, 0.4f}, u));
    world.addInstance(world.addMesh(room), Mat4{});
    furnaceSky(world);
    world.camera.position = {0, 1, 2.5f};
    world.camera.target = {0, 0.8f, 0};
    world.camera.verticalFov = 0.6f;
    return world;
}

World furnaceSphere(const Material &material) {
    World world;
    int m = world.addMaterial(material);
    world.addInstance(world.addMesh(sphereMesh({0, 0, 0}, 1, 96, 48, static_cast<std::uint32_t>(m))), Mat4{});
    furnaceSky(world);
    world.camera.position = {0, 0, 4};
    world.camera.target = {0, 0, 0};
    world.camera.verticalFov = 0.3f;
    return world;
}

double slab(float tilt) {
    World world;
    Material glass;
    glass.colour = {1, 1, 1};
    glass.transmission = 1;
    glass.ior = 1.5f;
    glass.roughness = 0;
    int m = world.addMaterial(glass);
    world.addInstance(world.addMesh(boxMesh({-60, -0.2f, -60}, {60, 0, 60}, static_cast<std::uint32_t>(m))), Mat4{});
    world.sky.zenith = world.sky.horizon = {0, 0, 0};
    world.sky.ground = {1, 1, 1};
    world.sun.intensity = 0;
    Vec3 down{std::sin(tilt), -std::cos(tilt), 0};
    world.camera.position = Vec3{0, 0, 0} - down * 3;
    world.camera.target = {0, 0, 0};
    world.camera.up = {0, 0, 1};
    world.camera.verticalFov = 0.002f;
    world.settings.rouletteStart = 64;
    return render(world, 1024, 8, 8);
}

double pixelError(const std::vector<Vec4> &a, const std::vector<Vec4> &b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) sum += std::fabs(a[i].x - b[i].x) + std::fabs(a[i].y - b[i].y) + std::fabs(a[i].z - b[i].z);
    return sum / (3.0 * static_cast<double>(a.size()));
}

}

int main() {
    std::printf("  %u workers\n", Workers::shared().size());
    {
        Material lambert;
        lambert.colour = {1, 1, 1};
        lambert.specular = 0;
        lambert.roughness = 1;
        World a = furnaceBox(lambert);
        double v = render(a, 128);
        std::printf("  white furnace, white Lambert box: %.4f\n", v);
        check(std::fabs(v - 1) < 0.01, "a white Lambert box in a white sky is exactly as bright as the sky");

        Material plastic = lambert;
        plastic.specular = 0.5f;
        plastic.roughness = 0.4f;
        World b = furnaceBox(plastic);
        v = render(b, 128);
        std::printf("  white furnace, white glossy plastic box: %.4f\n", v);
        check(v <= 1.01 && v > 0.75, "glossy plastic creates no energy over many bounces");
        World b2 = furnaceSphere(plastic);
        v = render(b2, 128);
        std::printf("  white furnace, white glossy plastic sphere: %.4f\n", v);
        check(v <= 1.01 && v > 0.9, "glossy plastic loses little in one bounce");

        Material metal;
        metal.colour = {1, 1, 1};
        metal.metallic = 1;
        metal.roughness = 0.5f;
        World c = furnaceSphere(metal);
        v = render(c, 128);
        std::printf("  white furnace, white rough metal sphere: %.4f\n", v);
        check(v <= 1.01 && v > 0.9, "rough metal with full Fresnel creates no energy and loses little in one bounce");

        Material glass;
        glass.colour = {1, 1, 1};
        glass.transmission = 1;
        glass.ior = 1.5f;
        glass.roughness = 0;
        World d = furnaceSphere(glass);
        v = render(d, 128);
        std::printf("  white furnace, clear glass sphere: %.4f\n", v);
        check(std::fabs(v - 1) < 0.01, "clear glass in a white sky is exactly as bright as the sky");

        Material frosted = glass;
        frosted.roughness = 0.3f;
        World e = furnaceSphere(frosted);
        v = render(e, 128);
        std::printf("  white furnace, frosted glass sphere: %.4f\n", v);
        check(v <= 1.01 && v > 0.85, "frosted glass creates no energy and loses little");
    }

    {
        for (float tilt : {0.0f, 0.6f}) {
            double measured = slab(tilt);
            float r = numen::light::sampling::fresnel(std::cos(tilt), 1.5f);
            double expected = (1 - r) / (1 + r);
            std::printf("  glass slab at %.2f rad: transmittance %.4f, analytic %.4f\n", tilt, measured, expected);
            check(std::fabs(measured - expected) < 0.006, "a glass slab transmits (1-R)/(1+R) at " + std::to_string(tilt) + " rad");
        }
    }

    {
        constexpr int kW = 96, kH = 64;
        GuideBuffers guides;
        guides.resize(kW * kH);
        std::vector<Vec4> clean(kW * kH), noisy(kW * kH);
        std::mt19937 random(5);
        std::normal_distribution<float> noise(0, 1);
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                std::size_t k = static_cast<std::size_t>(y) * kW + x;
                bool left = x < kW / 2;
                guides.position[k] = {static_cast<float>(x), static_cast<float>(y), 5, 5};
                guides.normal[k] = left ? Vec4{0, 0, 1, 0} : Vec4{0.6f, 0, 0.8f, 1};
                guides.motion[k] = {x + 0.5f, y + 0.5f, 0, 0};
                guides.modulation[k] = {1, 1, 1, 1};
                float v = left ? 0.2f : 0.8f;
                clean[k] = {v, v, v, 1};
            }
        auto stats = [&](const std::vector<Vec4> &image, int from, int to, double &mean, double &variance) {
            double s = 0, s2 = 0;
            int n = 0;
            for (int y = 4; y < kH - 4; ++y)
                for (int x = from; x < to; ++x) {
                    double v = image[static_cast<std::size_t>(y) * kW + x].x;
                    s += v;
                    s2 += v * v;
                    ++n;
                }
            mean = s / n;
            variance = s2 / n - mean * mean;
        };
        Denoiser denoiser;
        std::vector<Vec4> out;
        double firstReduction = 0;
        for (int frame = 0; frame < 8; ++frame) {
            for (std::size_t k = 0; k < clean.size(); ++k) {
                float v = clean[k].x * std::max(0.0f, 1 + 0.6f * noise(random));
                noisy[k] = {v, v, v, 1};
            }
            denoiser.run(kW, kH, noisy, guides);
            out = denoiser.result(guides);
            if (frame == 0) {
                double m0, v0, m1, v1;
                stats(noisy, 4, kW / 2 - 4, m0, v0);
                stats(out, 4, kW / 2 - 4, m1, v1);
                firstReduction = v0 / std::max(v1, 1e-12);
            }
        }
        double mn, vn, md, vd, mr, vr;
        stats(noisy, kW / 2 + 4, kW - 4, mn, vn);
        stats(out, kW / 2 + 4, kW - 4, md, vd);
        stats(out, 4, kW / 2 - 4, mr, vr);
        double edgeLeft = 0, edgeRight = 0;
        for (int y = 4; y < kH - 4; ++y) {
            edgeLeft += out[static_cast<std::size_t>(y) * kW + kW / 2 - 1].x;
            edgeRight += out[static_cast<std::size_t>(y) * kW + kW / 2].x;
        }
        edgeLeft /= kH - 8;
        edgeRight /= kH - 8;
        double sharpness = (edgeRight - edgeLeft) / 0.6;
        std::printf("  denoiser: variance %.5f -> %.6f (%.0fx; one frame %.0fx), means %.3f %.3f, edge sharpness %.3f\n", vn, vd, vn / vd, firstReduction, mr,
                    md, sharpness);
        check(firstReduction > 10, "one frame of the spatial filter cuts noise variance more than tenfold");
        check(vn / vd > 50, "eight frames of temporal and spatial filtering cut noise variance more than fiftyfold");
        check(sharpness > 0.9, "the edge between two surfaces stays sharp: more than 90% of its step remains");
        check(std::fabs(md - 0.8) < 0.03 && std::fabs(mr - 0.2) < 0.02, "the filter keeps each surface's brightness");
    }

    {
        World world;
        buildCornell(world, {true, false});
        world.settings.width = 96;
        world.settings.height = 96;
        world.settings.mode = Mode::Path;
        world.settings.maxBounces = 8;
        world.settings.samplesPerFrame = 512;
        world.settings.denoise = false;
        world.commit();
        Processor reference;
        auto start = std::chrono::steady_clock::now();
        reference.render(world);
        double ms = since(start);
        std::printf("  Cornell box with glass, 96x96 at 512 samples: %.0f ms, %.1f million rays a second\n", ms, reference.rays() / ms / 1000);
        world.settings.samplesPerFrame = 1;
        world.settings.denoise = true;
        world.settings.seed = 3;
        world.commit();
        Processor noisy;
        noisy.render(world);
        double raw = pixelError(noisy.beauty(), reference.beauty());
        double filtered = pixelError(noisy.output(), reference.beauty());
        std::printf("  one sample: mean error %.4f raw, %.4f denoised\n", raw, filtered);
        check(filtered < raw * 0.5, "the denoiser halves the error of a one-sample picture");
        Vec3 mean = meanOf(reference.beauty());
        check(mean.x > 0.05f && mean.x < 2 && mean.y > 0.05f && std::isfinite(mean.z), "the Cornell box is lit");
        world.settings.samplesPerFrame = 64;
        world.settings.denoise = false;
        world.settings.seed = 9;
        world.commit();
        Processor progressive;
        double errors[3];
        for (int frame = 0; frame < 16; ++frame) {
            progressive.render(world);
            world.advance();
            world.commit();
            if (frame == 0) errors[0] = pixelError(progressive.beauty(), reference.beauty());
            if (frame == 3) errors[1] = pixelError(progressive.beauty(), reference.beauty());
            if (frame == 15) errors[2] = pixelError(progressive.beauty(), reference.beauty());
        }
        std::printf("  progressive: error at 64, 256, 1024 samples: %.4f %.4f %.4f\n", errors[0], errors[1], errors[2]);
        check(progressive.accumulated() == 16, "progressive accumulation counts every frame");
        check(errors[1] < errors[0] * 0.75 && errors[2] < errors[1] * 0.75, "progressive accumulation converges");
        world.camera.position.x += 0.01f;
        world.commit();
        progressive.render(world);
        check(progressive.accumulated() == 1, "accumulation starts again when the camera moves");
    }

    {
        World world;
        buildCornell(world, {false, true});
        world.points.push_back({{0.3f, 1.6f, 0.4f}, {1, 0.9f, 0.7f}, 1.5f, 0.05f});
        world.settings.width = 64;
        world.settings.height = 64;
        for (Mode mode : {Mode::Raster, Mode::Hybrid, Mode::Path}) {
            world.settings.mode = mode;
            world.commit();
            Processor p;
            p.render(world);
            Vec3 m = meanOf(p.output());
            bool finite = true;
            for (const auto &v : p.output()) finite = finite && std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
            std::printf("  mode %d: mean %.3f %.3f %.3f in %.1f ms\n", static_cast<int>(mode), m.x, m.y, m.z, p.milliseconds());
            check(finite && m.x > 0.02f, "mode " + std::to_string(static_cast<int>(mode)) + " draws a finite, lit picture");
        }
    }

    {
        World world;
        buildCornell(world, {true, false});
        world.commit();
        std::mt19937 random(3);
        std::uniform_real_distribution<float> where(-0.95f, 0.95f), unit(-1, 1);
        std::vector<Ray> rays(2000000);
        for (auto &r : rays) {
            Vec3 d;
            do d = {unit(random), unit(random), unit(random)};
            while (dot(d, d) > 1 || dot(d, d) < 1e-3f);
            r = {{where(random), 1 + where(random), where(random)}, normalize(d)};
        }
        std::vector<TraceHit> hits(rays.size());
        auto start = std::chrono::steady_clock::now();
        traceRays(world.packed(), rays, hits);
        double closest = since(start);
        start = std::chrono::steady_clock::now();
        traceRays(world.packed(), rays, hits, true);
        double any = since(start);
        std::printf("  processor: %.1f million closest-hit rays a second, %.1f million any-hit\n", rays.size() / closest / 1000, rays.size() / any / 1000);
        check(rays.size() / closest / 1000 > 5, "the processor traces more than five million rays a second");
    }

    return numen::testing::finish("light.render");
}
