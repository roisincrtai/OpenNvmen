#pragma once

#include "font.hpp"

#include <map>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>
#include <vector>

namespace nvmen::text {

class Letter {
public:
    Letter(Outline outline, float scale) : outline_(std::move(outline)), scale_(scale) {}

    bool empty() const { return outline_.empty(); }
    std::shared_ptr<const Coverage> at(float across, float down) const;

private:
    static constexpr std::size_t kMostSizes = 4;

    Outline outline_;
    float scale_ = 1;
    mutable std::mutex mutex_;
    mutable std::vector<std::pair<std::pair<float, float>, std::shared_ptr<const Coverage>>> made_;
};

class Lettering {
public:
    struct Placed {
        std::shared_ptr<const Letter> letter;
        float x = 0;
    };
    struct Line {
        std::vector<Placed> letters;
        float width = 0;
    };

    Lettering(std::shared_ptr<const Font> font, float pixels);

    float ascent() const;
    float descent() const;
    float lineHeight() const;
    float advance(char32_t codepoint) const;
    bool has(char32_t codepoint) const { return font_->glyph(codepoint) != 0; }
    std::shared_ptr<const Letter> letter(char32_t codepoint) const;
    Line line(std::u32string_view text) const;
    Coverage draw(std::u32string_view text, float magnified = 1) const;

private:
    std::shared_ptr<const Font> font_;
    float scale_ = 1;
    mutable std::mutex mutex_;
    mutable std::map<std::uint32_t, std::shared_ptr<const Letter>> letters_;
};

}
