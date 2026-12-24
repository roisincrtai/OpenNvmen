#include "../check.hpp"
#include "audio/spectral.hpp"

#include <cmath>
#include <numbers>
#include <stdexcept>

using numen::audio::SpectralResynthesis;
using numen::testing::check;
using numen::testing::finish;

int main() {
    using Transform = SpectralResynthesis;
    Transform transform;
    Transform::Frame frame;
    // The DFT of a constant multiplied by a periodic Hann window has
    // energy only at DC and at the adjacent positive and negative bins.
    frame.left[0] = 0.5f;
    frame.left[1] = -0.25f;
    std::vector<float> l(5003), r(l.size());
    for (int t = -Transform::hop; t < static_cast<int>(l.size()) + Transform::size / 2; t += Transform::hop)
        transform.add(frame, t, l, r);
    bool unity = true;
    for (std::size_t i = 0; i < l.size(); ++i)
        unity &= std::abs(l[i] - 1) < 1e-5f && std::abs(r[i]) < 1e-5f;
    check(unity, "constant gain through the first and last partial frames, no crosstalk");

    // A unit impulse in the right channel checks phase and bin ordering.
    frame = {};
    constexpr int offset = 37;
    for (int k = 0; k <= Transform::size / 2; ++k) {
        const double a = -2 * std::numbers::pi * k * (Transform::size / 2 + offset) / Transform::size;
        frame.right[k] = Transform::Bin(std::cos(a), std::sin(a)) / float(Transform::size);
    }
    transform.add(frame, 2000, l, r);
    const double height = (1 + std::cos(2 * std::numbers::pi * offset / Transform::size)) / 3;
    bool aligned = true;
    for (std::size_t i = 0; i < r.size(); ++i)
        aligned &= std::abs(l[i] - 1) < 1e-5f && std::abs(r[i] - (i == 2000 + offset ? height : 0)) < 1e-5;
    check(aligned, "right-channel impulse arrives at the measured sample");
    bool caught = false;
    try {
        transform.add(frame, 0, l, {});
    } catch (const std::invalid_argument &) {
        caught = true;
    }
    check(caught, "unequal channel lengths rejected");
    return finish("spectral");
}
