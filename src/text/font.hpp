#pragma once

#include "outline.hpp"
#include "postscript.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace nvmen::text {

class Font {
public:
    static std::optional<Font> read(std::vector<std::uint8_t> bytes, std::string &error, int face = 0);
    static int faces(std::span<const std::uint8_t> bytes);

    const std::string &name() const { return name_; }
    int unitsPerEm() const { return unitsPerEm_; }
    int ascender() const { return ascender_; }
    int descender() const { return descender_; }
    int lineGap() const { return lineGap_; }
    std::size_t glyphs() const { return glyphs_; }

    std::uint32_t glyph(char32_t codepoint) const;
    int advance(std::uint32_t glyph) const;
    Outline outline(std::uint32_t glyph) const;

private:
    struct Range {
        std::uint32_t first = 0;
        std::uint32_t last = 0;
        std::uint32_t glyph = 0;
        std::int32_t delta = 0;
        std::size_t table = 0;
    };
    struct Spot {
        Point place;
        bool onCurve = true;
    };
    struct Table {
        std::size_t at = 0;
        std::size_t length = 0;
    };
    using Contour = std::vector<Spot>;

    BigEndian in() const { return BigEndian(*bytes_); }
    std::optional<Table> table(std::size_t start, const char *tag) const;
    bool readMap(Table map);
    std::string readName(Table names) const;
    std::optional<Table> shape(std::uint32_t glyph) const;
    void gather(std::uint32_t glyph, int depth, std::size_t &parts, std::vector<Contour> &contours) const;
    void gatherSimple(Table shape, int count, std::vector<Contour> &contours) const;

    std::shared_ptr<const std::vector<std::uint8_t>> bytes_;
    std::string name_;
    int unitsPerEm_ = 0;
    int ascender_ = 0;
    int descender_ = 0;
    int lineGap_ = 0;
    std::size_t glyphs_ = 0;
    bool longPlaces_ = false;
    Table places_;
    Table shapes_;
    std::size_t widths_ = 0;
    std::size_t widthCount_ = 0;
    bool wideMap_ = false;
    std::vector<Range> ranges_;
    std::optional<PostScriptShapes> curves_;
};

}
