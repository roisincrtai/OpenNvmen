#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace starfarer {

enum class Family { Violin, Viola, Cello, Contrabass, Horn, Trumpet, Trombone, Tuba, Soprano, Alto, Tenor, BassVoice, Distant, Depth };

class Colour {
public:
    static constexpr std::size_t kFrames = std::size_t{1} << 17;
    static constexpr std::size_t kLayers = 3;
    static constexpr int kApart = 3;

    static std::shared_ptr<const Colour> of(Family family, float pitch, int vowel);

    Colour(Family family, int pitch, int vowel);

    float pitch() const { return pitch_; }

    float read(std::size_t layer, float blend, double place) const {
        const std::size_t whole = static_cast<std::size_t>(place);
        const float t = static_cast<float>(place - static_cast<double>(whole));
        const float c0 = t * (-0.5f + t * (1 - 0.5f * t)), c1 = 1 + t * t * (1.5f * t - 2.5f), c2 = t * (0.5f + t * (2 - 1.5f * t)), c3 = t * t * (0.5f * t - 0.5f);
        const std::array<std::size_t, 4> at{(whole - 1) & kMask, whole & kMask, (whole + 1) & kMask, (whole + 2) & kMask};
        const auto &low = layers_[layer], &high = layers_[layer + 1];
        const float a = low[at[0]] * c0 + low[at[1]] * c1 + low[at[2]] * c2 + low[at[3]] * c3, b = high[at[0]] * c0 + high[at[1]] * c1 + high[at[2]] * c2 + high[at[3]] * c3;
        return (a + (b - a) * blend) * scale_;
    }

private:
    static constexpr std::size_t kMask = kFrames - 1;

    std::array<std::vector<std::int16_t>, kLayers> layers_;
    float pitch_ = 60;
    float scale_ = 0;
};

}
