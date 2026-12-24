#include "audio/spectral.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace numen::audio {

SpectralResynthesis::SpectralResynthesis() : work_(size), roots_(size / 2), reversed_(size), window_(size) {
    for (int i = 0; i < size; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / size;
        if (i < size / 2) roots_[i] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
        // Four overlapping squared Hann windows sum to 3/2.
        window_[i] = static_cast<float>((1.0 - std::cos(angle)) / 3.0);
        reversed_[i] = (reversed_[i / 2] >> 1) | ((i & 1) * (size / 2));
    }
}

void SpectralResynthesis::add(const Frame &frame, int centre, std::span<float> left, std::span<float> right) {
    if (left.size() != right.size()) throw std::invalid_argument("Stereo buffer size mismatch");
    const auto offset = static_cast<std::ptrdiff_t>(centre) - size / 2;
    if (offset >= std::ssize(left) || offset <= -size) return;

    // Pack the two real channels into one complex inverse transform.
    for (int i = 0; i <= size / 2; ++i) {
        const Bin l = frame.left[i], r = frame.right[i];
        if (i == 0 || i == size / 2) {
            work_[reversed_[i]] = {l.real(), r.real()};
        } else {
            const Bin ir{-r.imag(), r.real()};
            work_[reversed_[i]] = l + ir;
            work_[reversed_[size - i]] = std::conj(l - ir);
        }
    }
    for (int width = 2; width <= size; width *= 2) {
        const int half = width / 2;
        for (int base = 0; base < size; base += width) {
            for (int i = 0; i < half; ++i) {
                auto &even = work_[base + i];
                auto &odd = work_[base + half + i];
                const Bin product = odd * roots_[i * (size / width)];
                odd = even - product;
                even += product;
            }
        }
    }
    const auto begin = std::max<std::ptrdiff_t>(0, -offset);
    const auto end = std::min<std::ptrdiff_t>(size, std::ssize(left) - offset);
    for (auto i = begin; i < end; ++i) {
        left[offset + i] += work_[i].real() * window_[i];
        right[offset + i] += work_[i].imag() * window_[i];
    }
}

}
