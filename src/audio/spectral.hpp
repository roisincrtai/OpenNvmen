#pragma once

#include <array>
#include <complex>
#include <span>
#include <vector>

namespace numen::audio {

// Offline overlap-add for measured stereo spectra. Each channel is a one-sided
// DFT of a periodic Hann window, divided by the window size. Supply all frames
// intersecting the signal, including the zero-padded frames at both ends.
class SpectralResynthesis {
public:
    static constexpr int size = 4096;
    static constexpr int hop = size / 4;
    using Bin = std::complex<float>;
    struct Frame {
        std::array<Bin, size / 2 + 1> left{}, right{};
    };

    SpectralResynthesis();
    void add(const Frame &frame, int centre, std::span<float> left, std::span<float> right);

private:
    std::vector<Bin> work_, roots_;
    std::vector<int> reversed_;
    std::vector<float> window_;
};

}
