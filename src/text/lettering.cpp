#include "lettering.hpp"

#include <algorithm>
#include <cmath>

namespace nvmen::text {

std::shared_ptr<const Coverage> Letter::at(float across, float down) const {
    const std::pair size{across, down};
    std::lock_guard lock(mutex_);
    const auto found = std::ranges::find(made_, size, [](const auto &entry) { return entry.first; });
    if (found != made_.end()) {
        std::rotate(found, found + 1, made_.end());
        return made_.back().second;
    }
    if (made_.size() >= kMostSizes) made_.erase(made_.begin());
    return made_.emplace_back(size, std::make_shared<const Coverage>(cover(outline_, {scale_ * across, scale_ * down, {}}))).second;
}

Lettering::Lettering(std::shared_ptr<const Font> font, float pixels)
    : font_(std::move(font)), scale_(pixels / static_cast<float>(font_->unitsPerEm())) {}

float Lettering::ascent() const { return static_cast<float>(font_->ascender()) * scale_; }

float Lettering::descent() const { return static_cast<float>(-font_->descender()) * scale_; }

float Lettering::lineHeight() const { return ascent() + descent() + static_cast<float>(font_->lineGap()) * scale_; }

float Lettering::advance(char32_t codepoint) const { return static_cast<float>(font_->advance(font_->glyph(codepoint))) * scale_; }

std::shared_ptr<const Letter> Lettering::letter(char32_t codepoint) const {
    const std::uint32_t glyph = font_->glyph(codepoint);
    std::lock_guard lock(mutex_);
    auto &letter = letters_[glyph];
    if (!letter) letter = std::make_shared<const Letter>(font_->outline(glyph), scale_);
    return letter;
}

Lettering::Line Lettering::line(std::u32string_view text) const {
    Line line;
    for (const char32_t c : text) {
        line.letters.push_back({letter(c), line.width});
        line.width += advance(c);
    }
    return line;
}

Coverage Lettering::draw(std::u32string_view text, float magnified) const {
    const Line line = this->line(text);
    std::vector<std::pair<int, std::shared_ptr<const Coverage>>> drawn;
    Coverage sheet;
    int right = 0, bottom = 0;
    for (const Placed &placed : line.letters) {
        auto coverage = placed.letter->at(magnified, magnified);
        if (coverage->empty()) continue;
        const int x = static_cast<int>(std::lround(placed.x * magnified)) + coverage->left;
        sheet.left = drawn.empty() ? x : std::min(sheet.left, x);
        sheet.top = drawn.empty() ? coverage->top : std::min(sheet.top, coverage->top);
        right = drawn.empty() ? x + coverage->width : std::max(right, x + coverage->width);
        bottom = drawn.empty() ? coverage->top + coverage->height : std::max(bottom, coverage->top + coverage->height);
        drawn.emplace_back(x, std::move(coverage));
    }
    if (drawn.empty()) return sheet;
    sheet.width = right - sheet.left;
    sheet.height = bottom - sheet.top;
    sheet.alpha.assign(static_cast<std::size_t>(sheet.width) * static_cast<std::size_t>(sheet.height), 0);
    for (const auto &[x, coverage] : drawn) {
        for (int row = 0; row < coverage->height; ++row) {
            for (int column = 0; column < coverage->width; ++column) {
                auto &to = sheet.alpha[static_cast<std::size_t>(coverage->top - sheet.top + row) * static_cast<std::size_t>(sheet.width) +
                                       static_cast<std::size_t>(x - sheet.left + column)];
                to = std::max(to, coverage->alpha[static_cast<std::size_t>(row * coverage->width + column)]);
            }
        }
    }
    return sheet;
}

}
