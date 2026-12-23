#include "../check.hpp"
#include "light/processor.hpp"

#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <string>
#include <vector>

using namespace numen;
using namespace numen::light;
using numen::testing::check;

namespace {

constexpr int kThetaBins = 16;
constexpr int kPhiBins = 32;

struct ChiSquare {
    double statistic = 0;
    double critical = 0;
    int degrees = 0;
};

ChiSquare chiSquare(const std::vector<double> &observed, const std::vector<double> &expected, double z = 3.09) {
    ChiSquare out;
    double pooledObserved = 0, pooledExpected = 0;
    int bins = 0;
    for (std::size_t i = 0; i < observed.size(); ++i) {
        if (expected[i] < 5) {
            pooledObserved += observed[i];
            pooledExpected += expected[i];
            continue;
        }
        out.statistic += (observed[i] - expected[i]) * (observed[i] - expected[i]) / expected[i];
        ++bins;
    }
    if (pooledExpected >= 5) {
        out.statistic += (pooledObserved - pooledExpected) * (pooledObserved - pooledExpected) / pooledExpected;
        ++bins;
    }
    out.degrees = bins - 1;
    double k = out.degrees;
    double c = 1 - 2 / (9 * k) + z * std::sqrt(2 / (9 * k));
    out.critical = k * c * c * c;
    return out;
}

int binOf(Vec3 l) {
    int t = std::min(static_cast<int>(l.z * kThetaBins), kThetaBins - 1);
    float phi = std::atan2(l.y, l.x);
    if (phi < 0) phi += 2 * kPi;
    int p = std::min(static_cast<int>(phi / (2 * kPi) * kPhiBins), kPhiBins - 1);
    return t * kPhiBins + p;
}

std::vector<double> integrate(const std::function<double(Vec3)> &pdf, double samples, double &mass) {
    std::vector<double> expected(kThetaBins * kPhiBins, 0.0);
    constexpr int kSub = 24;
    mass = 0;
    for (int t = 0; t < kThetaBins; ++t)
        for (int p = 0; p < kPhiBins; ++p) {
            double sum = 0;
            for (int i = 0; i < kSub; ++i)
                for (int j = 0; j < kSub; ++j) {
                    double z = (t + (i + 0.5) / kSub) / kThetaBins;
                    double phi = (p + (j + 0.5) / kSub) / kPhiBins * 2 * kPi;
                    double s = std::sqrt(std::max(0.0, 1 - z * z));
                    sum += pdf({static_cast<float>(s * std::cos(phi)), static_cast<float>(s * std::sin(phi)), static_cast<float>(z)});
                }
            double area = (1.0 / kThetaBins) * (2 * kPi / kPhiBins);
            double integral = sum / (kSub * kSub) * area;
            mass += integral;
            expected[t * kPhiBins + p] = integral * samples;
        }
    return expected;
}

}

int main() {
    std::mt19937 random(11);
    std::uniform_real_distribution<float> unit(0, 1);
    constexpr int kSamples = 400000;

    {
        std::vector<double> observed(kThetaBins * kPhiBins, 0.0);
        for (int i = 0; i < kSamples; ++i) {
            Vec3 l = sampling::cosine(unit(random), unit(random));
            observed[binOf(l)] += 1;
        }
        double mass = 0;
        auto expected = integrate([](Vec3 l) { return l.z / kPi; }, kSamples, mass);
        ChiSquare c = chiSquare(observed, expected);
        std::printf("  cosine: chi-square %.1f, critical %.1f, %d degrees, mass %.4f\n", c.statistic, c.critical, c.degrees, mass);
        check(c.statistic < c.critical, "cosine-weighted directions follow cos/pi");
        check(std::fabs(mass - 1) < 2e-3, "the cosine density integrates to one");
    }

    for (float alpha : {0.3f, 0.6f, 1.0f}) {
        for (float view : {0.0f, 0.7f, 1.3f}) {
            Vec3 v{std::sin(view), 0, std::cos(view)};
            std::vector<double> observed(kThetaBins * kPhiBins, 0.0);
            int rejected = 0;
            for (int i = 0; i < kSamples; ++i) {
                Vec3 h = sampling::ggxVisible(v, alpha, unit(random), unit(random));
                Vec3 l = h * (2 * dot(v, h)) - v;
                if (l.z <= 0) {
                    ++rejected;
                    continue;
                }
                observed[binOf(l)] += 1;
            }
            double mass = 0;
            auto expected = integrate([&](Vec3 l) { return sampling::ggxPdf(v, l, alpha); }, kSamples, mass);
            ChiSquare c = chiSquare(observed, expected);
            double kept = 1.0 - static_cast<double>(rejected) / kSamples;
            std::printf("  GGX alpha %.1f view %.1f: chi-square %.1f, critical %.1f, %d degrees, mass %.4f, kept %.4f\n", alpha, view, c.statistic,
                        c.critical, c.degrees, mass, kept);
            std::string name = "GGX visible normals at alpha " + std::to_string(alpha) + " view " + std::to_string(view);
            check(c.statistic < c.critical, name + " follow their density");
            check(std::fabs(mass - kept) < 5e-3, name + ": the density's mass equals the share of samples above the surface");
        }
    }

    for (float alpha : {0.05f, 0.3f, 0.8f}) {
        double sum = 0;
        constexpr int kSteps = 200000;
        for (int i = 0; i < kSteps; ++i) {
            double z = (i + 0.5) / kSteps;
            sum += sampling::ggxDistribution(static_cast<float>(z), alpha) * z * 2 * kPi / kSteps;
        }
        check(std::fabs(sum - 1) < 2e-3, "the GGX distribution projects to one at alpha " + std::to_string(alpha));
    }

    check(std::fabs(sampling::fresnel(1, 1.5f) - 0.04f) < 1e-5f, "Fresnel at normal incidence into glass is 4%");
    check(sampling::fresnel(0.1f, 1 / 1.5f) == 1.0f, "light inside glass beyond the critical angle reflects in full");

    {
        bool stratified = true;
        for (std::uint32_t seed : {1u, 77u, 123456u})
            for (std::uint32_t dimension = 0; dimension < 6; ++dimension)
                for (std::uint32_t block = 0; block < 2; ++block)
                    for (int a = 0; a <= 8; ++a) {
                        int columns = 1 << a, rows = 1 << (8 - a);
                        std::vector<int> counts(256, 0);
                        for (std::uint32_t i = 0; i < 256; ++i) {
                            auto [x, y] = sampling::sobol(block * 256 + i, seed, dimension);
                            int cx = std::min(static_cast<int>(x * columns), columns - 1), cy = std::min(static_cast<int>(y * rows), rows - 1);
                            ++counts[cy * columns + cx];
                        }
                        for (int c : counts) stratified = stratified && c == 1;
                    }
        check(stratified, "every run of 256 Owen-scrambled Sobol points fills every elementary interval once");
        double mx = 0, my = 0, mxy = 0;
        constexpr int kPoints = 65536;
        for (std::uint32_t i = 0; i < kPoints; ++i) {
            auto [x, y] = sampling::sobol(i, 99, 3);
            mx += x;
            my += y;
            mxy += x * y;
        }
        mx /= kPoints;
        my /= kPoints;
        mxy /= kPoints;
        check(std::fabs(mx - 0.5) < 1e-3 && std::fabs(my - 0.5) < 1e-3 && std::fabs(mxy - 0.25) < 1e-3, "Sobol points are uniform and uncorrelated");
        auto [a0, b0] = sampling::sobol(5, 1, 0);
        auto [a1, b1] = sampling::sobol(5, 2, 0);
        auto [a2, b2] = sampling::sobol(5, 1, 1);
        check(a0 != a1 && a0 != a2 && b0 != b1 && b0 != b2, "seeds and dimensions scramble differently");
    }

    {
        Material plastic;
        plastic.colour = {0.6f, 0.3f, 0.2f};
        plastic.roughness = 0.4f;
        Material metal;
        metal.colour = {0.9f, 0.8f, 0.5f};
        metal.metallic = 1;
        metal.roughness = 0.3f;
        for (const Material &m : {plastic, metal}) {
            Vec3 v = normalize(Vec3{0.5f, 0.1f, 0.8f});
            double estimate = 0;
            constexpr int kN = 200000;
            bool consistent = true;
            for (int i = 0; i < kN; ++i) {
                Vec3 l, w;
                float pdf;
                if (!sampling::sampleBsdf(m, v, unit(random), unit(random), unit(random), unit(random), l, w, pdf)) continue;
                float evalPdf;
                Vec3 f = sampling::evalBsdf(m, v, l, evalPdf);
                if (std::fabs(evalPdf - pdf) > 1e-3f * pdf || !near(w, f / pdf, 1e-3f * (1 + length(w)))) consistent = false;
                estimate += (w.x + w.y + w.z) / 3;
            }
            estimate /= kN;
            double uniform = 0;
            for (int i = 0; i < kN; ++i) {
                Vec3 l = sampling::cosine(unit(random), unit(random));
                float pdf;
                Vec3 f = sampling::evalBsdf(m, v, l, pdf);
                uniform += (f.x + f.y + f.z) / 3 / (l.z / kPi);
            }
            uniform /= kN;
            std::printf("  albedo by BSDF sampling %.4f, by cosine sampling %.4f\n", estimate, uniform);
            check(consistent, "sampled weights and densities match evaluation");
            check(std::fabs(estimate - uniform) < 0.01, "importance sampling and cosine sampling estimate the same albedo");
            check(estimate <= 1.0, "a surface reflects no more than it receives");
        }
    }

    return numen::testing::finish("light.sampling");
}
