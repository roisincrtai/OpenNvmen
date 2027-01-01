#include "font.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace nvmen::text {

namespace {

constexpr std::uint32_t kPlain = 0x00010000, kApple = 0x74727565, kCurves = 0x4f54544f, kCollection = 0x74746366;
constexpr int kMostDepth = 8;
constexpr std::size_t kMostParts = 256;
constexpr std::size_t kMostPoints = 65536;
constexpr std::size_t kMostRanges = 1 << 20;
constexpr int kFamilyName = 1;

enum PointFlag : unsigned { kOnCurve = 1, kShortX = 2, kShortY = 4, kRepeat = 8, kSameX = 16, kSameY = 32 };
enum PartFlag : unsigned { kWords = 1, kOffsets = 2, kOneScale = 8, kMoreParts = 0x20, kTwoScales = 0x40, kMatrix = 0x80 };

std::size_t startOf(const BigEndian &in, int face) {
    if (in.u32(0) != kCollection) return 0;
    return in.u32(12 + 4 * static_cast<std::size_t>(face));
}

float fixed(std::int16_t value) { return static_cast<float>(value) / 16384.0f; }

void appendUtf8(std::string &out, std::uint32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xc0 | c >> 6);
        out += static_cast<char>(0x80 | (c & 0x3f));
    } else {
        out += static_cast<char>(0xe0 | c >> 12);
        out += static_cast<char>(0x80 | (c >> 6 & 0x3f));
        out += static_cast<char>(0x80 | (c & 0x3f));
    }
}

}

int Font::faces(std::span<const std::uint8_t> bytes) {
    const BigEndian in(bytes);
    if (!in.has(0, 12)) return 0;
    return in.u32(0) == kCollection ? static_cast<int>(std::min<std::size_t>(in.u32(8), (bytes.size() - 12) / 4)) : 1;
}

std::optional<Font> Font::read(std::vector<std::uint8_t> bytes, std::string &error, int face) {
    if (face < 0 || face >= faces(bytes)) {
        error = "there is no such face in the font";
        return std::nullopt;
    }
    Font font;
    font.bytes_ = std::make_shared<const std::vector<std::uint8_t>>(std::move(bytes));
    const BigEndian in = font.in();
    const std::size_t start = startOf(in, face);
    const std::uint32_t version = in.u32(start);
    if (!in.has(start, 12) || (version != kPlain && version != kApple && version != kCurves)) {
        error = "not a TrueType or OpenType font";
        return std::nullopt;
    }
    const auto head = font.table(start, "head"), lines = font.table(start, "hhea"), most = font.table(start, "maxp"), widths = font.table(start, "hmtx"),
               map = font.table(start, "cmap"), places = font.table(start, "loca"), shapes = font.table(start, "glyf"), curves = font.table(start, "CFF ");
    if (curves) font.curves_ = PostScriptShapes::read(in, curves->at, curves->length);
    if (!head || !lines || !most || !widths || !map || head->length < 54 || lines->length < 36 || most->length < 6 || (!font.curves_ && (!places || !shapes))) {
        error = "a font without its outline tables";
        return std::nullopt;
    }
    font.unitsPerEm_ = in.u16(head->at + 18);
    font.longPlaces_ = in.i16(head->at + 50) != 0;
    font.ascender_ = in.i16(lines->at + 4);
    font.descender_ = in.i16(lines->at + 6);
    font.lineGap_ = in.i16(lines->at + 8);
    font.widths_ = widths->at;
    font.widthCount_ = std::min<std::size_t>(in.u16(lines->at + 34), widths->length / 4);
    std::size_t shaped = 0;
    if (font.curves_) {
        shaped = font.curves_->glyphs();
    } else {
        font.places_ = *places;
        font.shapes_ = *shapes;
        const std::size_t entries = places->length / (font.longPlaces_ ? 4 : 2);
        shaped = entries > 0 ? entries - 1 : 0;
    }
    font.glyphs_ = std::min<std::size_t>(in.u16(most->at + 4), shaped);
    if (font.unitsPerEm_ < 16 || font.widthCount_ == 0) {
        error = "a font with unusable sizes";
        return std::nullopt;
    }
    if (!font.readMap(*map)) {
        error = "a font without a Unicode map";
        return std::nullopt;
    }
    if (const auto names = font.table(start, "name")) font.name_ = font.readName(*names);
    return font;
}

std::optional<Font::Table> Font::table(std::size_t start, const char *tag) const {
    const BigEndian in = this->in();
    const std::size_t count = in.u16(start + 4);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t record = start + 12 + 16 * i;
        if (!in.has(record, 16)) return std::nullopt;
        bool same = true;
        for (std::size_t k = 0; k < 4; ++k) same = same && in.u8(record + k) == static_cast<std::uint8_t>(tag[k]);
        if (!same) continue;
        const Table found{in.u32(record + 8), in.u32(record + 12)};
        return in.has(found.at, found.length) ? std::optional(found) : std::nullopt;
    }
    return std::nullopt;
}

std::string Font::readName(Table names) const {
    const BigEndian in = this->in();
    const std::size_t count = in.u16(names.at + 2), texts = names.at + in.u16(names.at + 4);
    std::string found;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t record = names.at + 6 + 12 * i;
        if (!in.has(record, 12)) break;
        const int platform = in.u16(record), language = in.u16(record + 4);
        if (in.u16(record + 6) != kFamilyName || (platform != 3 && platform != 0)) continue;
        const bool english = platform == 3 && (language & 0x3ff) == 9;
        if (!found.empty() && !english) continue;
        const std::size_t length = in.u16(record + 8), at = texts + in.u16(record + 10);
        found.clear();
        for (std::size_t k = 0; k + 1 < length && in.has(at + k, 2); k += 2) appendUtf8(found, in.u16(at + k));
        if (english) break;
    }
    return found;
}

bool Font::readMap(Table map) {
    const BigEndian in = this->in();
    std::optional<std::size_t> narrow, wide;
    const std::size_t count = in.u16(map.at + 2);
    for (std::size_t i = 0; i < count && 4 + 8 * (i + 1) <= map.length; ++i) {
        const std::size_t record = map.at + 4 + 8 * i, offset = in.u32(record + 4);
        const int platform = in.u16(record), encoding = in.u16(record + 2);
        if (offset >= map.length || !(platform == 0 || (platform == 3 && (encoding == 1 || encoding == 10)))) continue;
        const int format = in.u16(map.at + offset);
        if (format == 12) wide = map.at + offset;
        if (format == 4) narrow = map.at + offset;
    }
    if (wide) {
        wideMap_ = true;
        const std::size_t groups = std::min<std::size_t>(in.u32(*wide + 12), kMostRanges);
        for (std::size_t i = 0; i < groups && in.has(*wide + 16 + 12 * i, 12); ++i) {
            const std::size_t group = *wide + 16 + 12 * i;
            ranges_.push_back({in.u32(group), in.u32(group + 4), in.u32(group + 8), 0, 0});
        }
    } else if (narrow) {
        const std::size_t segments = in.u16(*narrow + 6) / 2;
        const std::size_t ends = *narrow + 14, starts = ends + 2 * segments + 2, deltas = starts + 2 * segments, tables = deltas + 2 * segments;
        if (!in.has(tables, 2 * segments)) return false;
        for (std::size_t i = 0; i < segments; ++i) {
            const std::size_t offsetAt = tables + 2 * i;
            const std::size_t offset = in.u16(offsetAt);
            ranges_.push_back({in.u16(starts + 2 * i), in.u16(ends + 2 * i), 0, in.i16(deltas + 2 * i), offset == 0 ? 0 : offsetAt + offset});
        }
    }
    std::ranges::sort(ranges_, {}, &Range::first);
    return !ranges_.empty();
}

std::uint32_t Font::glyph(char32_t codepoint) const {
    const auto after = std::ranges::upper_bound(ranges_, static_cast<std::uint32_t>(codepoint), {}, &Range::first);
    if (after == ranges_.begin()) return 0;
    const Range &range = *std::prev(after);
    if (codepoint > range.last) return 0;
    const std::uint32_t into = static_cast<std::uint32_t>(codepoint) - range.first;
    std::uint32_t found = 0;
    if (wideMap_) {
        found = range.glyph + into;
    } else if (range.table == 0) {
        found = (static_cast<std::uint32_t>(codepoint) + static_cast<std::uint32_t>(range.delta)) & 0xffff;
    } else {
        found = in().u16(range.table + 2 * static_cast<std::size_t>(into));
        if (found != 0) found = (found + static_cast<std::uint32_t>(range.delta)) & 0xffff;
    }
    return found < glyphs_ ? found : 0;
}

int Font::advance(std::uint32_t glyph) const { return in().u16(widths_ + 4 * std::min<std::size_t>(glyph, widthCount_ - 1)); }

std::optional<Font::Table> Font::shape(std::uint32_t glyph) const {
    if (glyph >= glyphs_) return std::nullopt;
    const BigEndian in = this->in();
    const std::size_t index = glyph;
    const auto place = [&](std::size_t i) { return longPlaces_ ? std::size_t{in.u32(places_.at + 4 * i)} : std::size_t{2} * in.u16(places_.at + 2 * i); };
    const std::size_t from = place(index), to = place(index + 1);
    if (to > shapes_.length || to < from + 10) return std::nullopt;
    return Table{shapes_.at + from, to - from};
}

void Font::gatherSimple(Table shape, int count, std::vector<Contour> &contours) const {
    const BigEndian in = this->in();
    const std::size_t end = shape.at + shape.length;
    std::size_t at = shape.at + 10;
    std::vector<std::size_t> ends(static_cast<std::size_t>(count));
    for (std::size_t &last : ends) {
        last = in.u16(at);
        at += 2;
    }
    const std::size_t points = ends.empty() ? 0 : ends.back() + 1;
    if (points == 0 || points > kMostPoints || !std::ranges::is_sorted(ends)) return;
    at += 2 + std::size_t{in.u16(at)};
    std::vector<std::uint8_t> flags;
    flags.reserve(points);
    while (flags.size() < points && at < end) {
        const std::uint8_t flag = in.u8(at++);
        const int times = flag & kRepeat ? in.u8(at++) + 1 : 1;
        for (int i = 0; i < times && flags.size() < points; ++i) flags.push_back(flag);
    }
    if (flags.size() < points) return;
    std::vector<Spot> spots(points);
    const auto along = [&](unsigned shortBit, unsigned sameBit, float Point::*axis) {
        int value = 0;
        for (std::size_t i = 0; i < points; ++i) {
            if (flags[i] & shortBit) {
                const int step = in.u8(at++);
                value += flags[i] & sameBit ? step : -step;
            } else if (!(flags[i] & sameBit)) {
                value += in.i16(at);
                at += 2;
            }
            spots[i].place.*axis = static_cast<float>(value);
            spots[i].onCurve = (flags[i] & kOnCurve) != 0;
        }
    };
    along(kShortX, kSameX, &Point::x);
    along(kShortY, kSameY, &Point::y);
    if (at > end) return;
    std::size_t first = 0;
    for (const std::size_t last : ends) {
        if (last < first) continue;
        contours.emplace_back(spots.begin() + static_cast<std::ptrdiff_t>(first), spots.begin() + static_cast<std::ptrdiff_t>(last + 1));
        first = last + 1;
    }
}

void Font::gather(std::uint32_t glyph, int depth, std::size_t &parts, std::vector<Contour> &contours) const {
    const auto shape = this->shape(glyph);
    if (!shape || depth > kMostDepth || ++parts > kMostParts) return;
    const BigEndian in = this->in();
    const int count = in.i16(shape->at);
    if (count >= 0) return gatherSimple(*shape, count, contours);
    std::size_t at = shape->at + 10;
    for (bool more = true; more && at + 4 <= shape->at + shape->length;) {
        const unsigned flags = in.u16(at);
        const std::uint32_t part = in.u16(at + 2);
        at += 4;
        Point offset;
        if (flags & kWords) {
            offset = {static_cast<float>(in.i16(at)), static_cast<float>(in.i16(at + 2))};
            at += 4;
        } else {
            offset = {static_cast<float>(in.i8(at)), static_cast<float>(in.i8(at + 1))};
            at += 2;
        }
        if (!(flags & kOffsets)) offset = {};
        std::array<float, 4> m{1, 0, 0, 1};
        const auto next = [&] {
            at += 2;
            return fixed(in.i16(at - 2));
        };
        if (flags & kOneScale) {
            m[0] = m[3] = next();
        } else if (flags & kTwoScales) {
            m[0] = next();
            m[3] = next();
        } else if (flags & kMatrix) {
            for (float &value : m) value = next();
        }
        const std::size_t before = contours.size();
        gather(part, depth + 1, parts, contours);
        for (std::size_t i = before; i < contours.size(); ++i) {
            for (Spot &spot : contours[i]) {
                const Point p = spot.place;
                spot.place = {m[0] * p.x + m[2] * p.y + offset.x, m[1] * p.x + m[3] * p.y + offset.y};
            }
        }
        more = (flags & kMoreParts) != 0;
    }
}

Outline Font::outline(std::uint32_t glyph) const {
    if (glyph >= glyphs_) return {};
    if (curves_) return curves_->outline(in(), glyph);
    std::vector<Contour> contours;
    std::size_t parts = 0;
    gather(glyph, 0, parts, contours);
    const auto between = [](Point a, Point b) { return Point{(a.x + b.x) / 2, (a.y + b.y) / 2}; };
    Outline outline;
    for (const Contour &contour : contours) {
        if (contour.size() < 2) continue;
        const auto first = static_cast<std::size_t>(std::ranges::find(contour, true, &Spot::onCurve) - contour.begin());
        const bool curved = first == contour.size();
        const Point start = curved ? between(contour.back().place, contour.front().place) : contour[first].place;
        outline.move(start);
        std::optional<Point> bend;
        for (std::size_t i = curved ? 0 : 1; i < contour.size(); ++i) {
            const Spot &spot = contour[((curved ? 0 : first) + i) % contour.size()];
            if (spot.onCurve) {
                if (bend) outline.quadratic(*bend, spot.place);
                else outline.line(spot.place);
                bend.reset();
            } else {
                if (bend) outline.quadratic(*bend, between(*bend, spot.place));
                bend = spot.place;
            }
        }
        if (bend) outline.quadratic(*bend, start);
    }
    return outline;
}

}
