#include "../check.hpp"
#include "text/lettering.hpp"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace nvmen::text;
using nvmen::testing::check;

namespace {

using Bytes = std::vector<std::uint8_t>;

struct Writer {
    Bytes bytes;

    Writer &u8(int value) {
        bytes.push_back(static_cast<std::uint8_t>(value));
        return *this;
    }
    Writer &u16(int value) { return u8(value >> 8).u8(value); }
    Writer &u32(std::uint32_t value) { return u16(static_cast<int>(value >> 16)).u16(static_cast<int>(value & 0xffff)); }
    Writer &words(std::initializer_list<int> values) {
        for (const int value : values) u16(value);
        return *this;
    }
    Writer &raw(std::initializer_list<int> values) {
        for (const int value : values) u8(value);
        return *this;
    }
    Writer &add(const Bytes &more) {
        bytes.insert(bytes.end(), more.begin(), more.end());
        return *this;
    }
};

using Tables = std::vector<std::pair<std::string_view, Bytes>>;

Bytes packed(std::uint32_t version, const Tables &tables, std::uint32_t moved = 0) {
    Writer out;
    out.u32(version).words({static_cast<int>(tables.size()), 0, 0, 0});
    std::uint32_t at = moved + 12 + 16 * static_cast<std::uint32_t>(tables.size());
    for (const auto &[tag, bytes] : tables) {
        for (const char c : tag) out.u8(c);
        out.u32(0).u32(at).u32(static_cast<std::uint32_t>(bytes.size()));
        at += static_cast<std::uint32_t>(bytes.size());
    }
    for (const auto &table : tables) out.add(table.second);
    return out.bytes;
}

Tables shared() {
    Writer head;
    head.u32(0x00010000).u32(0).u32(0).u32(0x5f0f3cf5).u16(0).u16(1000);
    head.bytes.resize(50);
    head.u16(0).u16(0);
    Writer lines;
    lines.u32(0x00010000).words({800, -200, 0});
    lines.bytes.resize(34);
    lines.u16(4);
    Writer most;
    most.u32(0x00005000).u16(4);
    Writer widths;
    widths.words({500, 0, 1000, 0, 900, 0, 800, 0});
    Writer map;
    map.words({0, 1, 3, 1}).u32(12);
    map.words({4, 32, 0, 4, 4, 1, 0}).words({0x43, 0xffff}).u16(0).words({0x41, 0xffff}).words({-0x40, 1}).words({0, 0});
    Writer names;
    names.words({0, 2, 30}).words({3, 1, 0x804, 1, 4, 0}).words({3, 1, 0x409, 1, 8, 4}).words({0x6d4b, 0x8bd5, 'T', 'e', 's', 't'});
    return {{"cmap", map.bytes}, {"head", head.bytes}, {"hhea", lines.bytes}, {"hmtx", widths.bytes}, {"maxp", most.bytes}, {"name", names.bytes}};
}

Tables quadratics() {
    Writer square;
    square.words({1, 0, 0, 1000, 1000, 3, 0}).raw({1, 1, 1, 1}).words({0, 0, 1000, 0}).words({0, 1000, 0, -1000});
    Writer composed;
    composed.words({-1, 100, 100, 600, 600, 0xb, 1, 100, 100, 0x2000});
    Writer round;
    round.words({1, 0, 0, 800, 800, 3, 0}).raw({0, 0, 0, 0}).words({0, 0, 800, 0}).words({0, 800, 0, -800});
    const int a = static_cast<int>(square.bytes.size() / 2), b = a + static_cast<int>(composed.bytes.size() / 2), c = b + static_cast<int>(round.bytes.size() / 2);
    Writer places;
    places.words({0, 0, a, b, c});
    Writer glyphs;
    glyphs.add(square.bytes).add(composed.bytes).add(round.bytes);
    Tables tables = shared();
    tables.push_back({"glyf", glyphs.bytes});
    tables.push_back({"loca", places.bytes});
    return tables;
}

Bytes listed(const std::vector<Bytes> &items) {
    Writer out;
    out.u16(static_cast<int>(items.size()));
    if (items.empty()) return out.bytes;
    out.u8(2);
    int at = 1;
    out.u16(at);
    for (const Bytes &item : items) out.u16(at += static_cast<int>(item.size()));
    for (const Bytes &item : items) out.add(item);
    return out.bytes;
}

Tables cubics() {
    const auto number = [](Writer &to, int value) { to.u8(28).u16(value); };
    Writer empty, square, called, round;
    empty.u8(14);
    for (const int value : {100, 200}) number(square, value);
    square.u8(21);
    for (const int value : {500, 400, -500}) number(square, value);
    square.u8(6).u8(14);
    number(called, -107);
    called.u8(10);
    number(round, 0);
    number(round, 400);
    round.u8(21);
    for (const int value : {221, 179, 179, 221}) number(round, value);
    for (const int value : {221, 179, -179, -221}) number(round, value);
    round.u8(30);
    for (const int value : {-221, -179, -179, -221}) number(round, value);
    for (const int value : {-221, -179, 179, 221}) number(round, value);
    round.u8(30).u8(14);
    Writer routine;
    number(routine, 50);
    routine.u8(22);
    for (const int value : {300, 300, -300}) number(routine, value);
    routine.u8(6).u8(11);
    const Bytes letters = listed({empty.bytes, square.bytes, called.bytes, round.bytes}), routines = listed({routine.bytes});
    Writer head;
    head.raw({1, 0, 4, 2}).add(listed({{'T'}}));
    const auto top = [&](int lettersAt, int privateAt) {
        Writer out;
        number(out, lettersAt);
        out.u8(17);
        number(out, 4);
        number(out, privateAt);
        out.u8(18);
        return listed({out.bytes});
    };
    const int lettersAt = static_cast<int>(head.bytes.size() + top(0, 0).size()) + 4, privateAt = lettersAt + static_cast<int>(letters.size());
    Writer table;
    table.add(head.bytes).add(top(lettersAt, privateAt)).add(listed({})).add(listed({})).add(letters);
    number(table, 4);
    table.u8(19).add(routines);
    Tables tables = shared();
    tables.push_back({"CFF ", table.bytes});
    return tables;
}

double area(const Coverage &coverage) {
    double total = 0;
    for (const std::uint8_t alpha : coverage.alpha) total += alpha / 255.0;
    return total;
}

std::optional<Font> made(const Bytes &bytes, int face = 0) {
    std::string error;
    auto font = Font::read(bytes, error, face);
    if (!font) std::fprintf(stderr, "%s\n", error.c_str());
    return font;
}

void filling() {
    Outline square;
    square.move({0, 0});
    square.line({0, 10});
    square.line({10, 10});
    square.line({10, 0});
    const Coverage whole = cover(square, {1, 1, {}});
    check(whole.left == 0 && whole.top == -10 && whole.width == 10 && whole.height == 10 && std::fabs(area(whole) - 100) < 0.01, "a square fills its pixels");
    const Coverage moved = cover(square, {1, 1, {0.5f, 0.25f}});
    check(moved.at(0, -5) == 128 && moved.at(5, -5) == 255 && moved.at(10, -5) == 128 && moved.at(5, -10) == 191 && moved.at(5, 0) == 64,
          "a square between the pixels covers its edges in part");
    const Coverage stretched = cover(square, {2, 3, {}});
    check(stretched.width == 20 && stretched.height == 30 && std::fabs(area(stretched) - 600) < 0.01, "across and down have sizes of their own");
    Outline slanted;
    slanted.move({0, 0});
    slanted.line({0, 7});
    slanted.line({31, 0});
    check(std::fabs(area(cover(slanted, {1, 1, {0.3f, 0.6f}})) - 108.5) < 0.6, "a flat slope covers its exact area");
    Outline ring = square;
    ring.move({2, 2});
    ring.line({8, 2});
    ring.line({8, 8});
    ring.line({2, 8});
    const Coverage hollow = cover(ring, {1, 1, {}});
    check(hollow.at(5, -5) == 0 && hollow.at(1, -5) == 255 && std::fabs(area(hollow) - 64) < 0.01, "a contour the other way round cuts a hole");
    Outline twice = square;
    twice.move({5, 0});
    twice.line({5, 10});
    twice.line({15, 10});
    twice.line({15, 0});
    check(std::fabs(area(cover(twice, {1, 1, {}})) - 150) < 0.01, "contours that overlap are filled once");
    constexpr float kBend = 0.5522847f;
    Outline circle;
    circle.move({1, 0});
    circle.cubic({1, kBend}, {kBend, 1}, {0, 1});
    circle.cubic({-kBend, 1}, {-1, kBend}, {-1, 0});
    circle.cubic({-1, -kBend}, {-kBend, -1}, {0, -1});
    circle.cubic({kBend, -1}, {1, -kBend}, {1, 0});
    for (const float size : {4.0f, 40.0f, 400.0f}) {
        const double exact = std::numbers::pi * size * size;
        check(std::fabs(area(cover(circle, {size, size, {}})) / exact - 1) < 0.01, "a circle keeps its area at size " + std::to_string(size));
    }
    check(cover({}, {1, 1, {}}).empty() && cover(square, {0, 1, {}}).empty() && cover(square, {1e6f, 1, {}}).empty(), "nothing, no size and too large a size give nothing");
}

void reading(const Tables &tables, std::uint32_t version, const char *kind) {
    const std::string what = std::string(kind) + ": ";
    const Bytes bytes = packed(version, tables);
    const auto font = made(bytes);
    check(font.has_value(), what + "the font is read");
    if (!font) return;
    check(font->name() == "Test" && font->unitsPerEm() == 1000 && font->ascender() == 800 && font->descender() == -200 && font->glyphs() == 4, what + "its name and sizes");
    check(font->glyph(U'A') == 1 && font->glyph(U'C') == 3 && font->glyph(U'D') == 0 && font->glyph(U'中') == 0, what + "letters find their glyphs");
    check(font->advance(2) == 900 && font->advance(99) == 800, what + "advances, the last one standing for the rest");
    check(font->outline(0).empty() && font->outline(99).empty(), what + "no outline for an empty or unknown glyph");
    check(font->outline(1).contours() == 1 && font->outline(2).contours() == 1 && font->outline(3).contours() == 1, what + "each letter is one contour");
    Writer collection;
    collection.u32(0x74746366).u32(0x00010000).u32(2).u32(20).u32(20).add(packed(version, tables, 20));
    const auto second = made(collection.bytes, 1);
    std::string error;
    check(Font::faces(collection.bytes) == 2 && second && second->outline(1).points().size() == font->outline(1).points().size(), what + "a face is read from a collection");
    check(!Font::read(collection.bytes, error, 2) && !error.empty(), what + "a face that is not there is refused");
    for (std::size_t cut = 0; cut < bytes.size(); cut += 5) {
        if (const auto part = Font::read(Bytes(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(cut)), error)) {
            for (std::uint32_t g = 0; g < 4; ++g) part->outline(g);
        }
    }
    for (std::size_t at = 0; at < bytes.size(); ++at) {
        for (const int change : {0xff, 0x01, 0x80}) {
            Bytes changed = bytes;
            changed[at] ^= static_cast<std::uint8_t>(change);
            if (const auto damaged = Font::read(std::move(changed), error)) {
                for (std::uint32_t g = 0; g < 4; ++g) cover(damaged->outline(g), {0.02f, 0.02f, {}});
            }
        }
    }
    check(!Font::read({}, error) && !error.empty(), what + "an empty file is not a font");
}

void shapes() {
    const auto covered = [](const Font &font, std::uint32_t glyph) { return area(cover(font.outline(glyph), {0.1f, 0.1f, {}})); };
    if (const auto font = made(packed(0x00010000, quadratics()))) {
        check(std::fabs(covered(*font, 1) - 10000) < 1 && std::fabs(covered(*font, 2) - 2500) < 1, "a composed letter is its part, moved and scaled");
        check(std::fabs(covered(*font, 3) / (6400 * 5.0 / 6) - 1) < 0.01, "a contour of bends alone is a smooth round");
    }
    if (const auto font = made(packed(0x4f54544f, cubics()))) {
        check(std::fabs(covered(*font, 1) - 2000) < 1, "lines along the axes close a rectangle");
        check(std::fabs(covered(*font, 2) - 900) < 1, "a routine draws its part of the letter");
        check(std::fabs(covered(*font, 3) / (std::numbers::pi * 1600) - 1) < 0.02, "curves that take turns make a circle");
    }
}

void lines() {
    auto font = made(packed(0x00010000, quadratics()));
    if (!font) return;
    const Lettering lettering(std::make_shared<const Font>(std::move(*font)), 20);
    check(lettering.ascent() == 16 && lettering.descent() == 4 && lettering.lineHeight() == 20 && lettering.advance(U'B') == 18, "a lettering measures in pixels");
    const auto line = lettering.line(U"ABA");
    check(line.letters.size() == 3 && line.width == 58 && line.letters[2].x == 38 && line.letters[0].letter == line.letters[2].letter, "a line places its letters");
    const auto once = line.letters[0].letter->at(1, 1), again = line.letters[0].letter->at(1, 1), large = line.letters[0].letter->at(3, 3);
    check(once == again && once->width == 20 && large->width == 60 && std::fabs(area(*large) - 3600) < 1, "a letter is drawn anew for every size and kept");
    for (int i = 2; i < 12; ++i) line.letters[0].letter->at(static_cast<float>(i), 1);
    check(line.letters[0].letter->at(1, 1)->width == 20, "a size that was let go is drawn again");
    const Coverage drawn = lettering.draw(U"AB"), fine = lettering.draw(U"AB", 4);
    check(drawn.left == 0 && drawn.top == -20 && drawn.width == 32 && drawn.at(10, -10) == 255 && drawn.at(21, -5) == 0 && drawn.at(25, -5) == 255, "a line is drawn in one picture");
    check(fine.width == 128 && std::fabs(area(fine) / 16 - area(drawn)) < 2, "a magnified line has the same shape");
    check(lettering.draw(U"").empty() && lettering.has(U'A') && !lettering.has(U'Z'), "no text draws nothing");
}

int show(const char *file, const char *text, float pixels) {
    std::ifstream in(file, std::ios::binary);
    const auto font = made(Bytes(std::istreambuf_iterator<char>(in), {}));
    if (!font) return 1;
    std::u32string letters;
    for (const unsigned char *c = reinterpret_cast<const unsigned char *>(text); *c; ++c) {
        if ((*c & 0xc0) == 0x80 && !letters.empty()) letters.back() = letters.back() << 6 | (*c & 0x3f);
        else letters += static_cast<char32_t>(*c < 0x80 ? *c : *c & (*c < 0xe0 ? 0x1f : 0x0f));
    }
    const Coverage drawn = Lettering(std::make_shared<const Font>(*font), pixels).draw(letters);
    std::printf("P5\n%d %d\n255\n", drawn.width, drawn.height);
    std::fwrite(drawn.alpha.data(), 1, drawn.alpha.size(), stdout);
    std::fprintf(stderr, "%s: %zu glyphs\n", font->name().c_str(), font->glyphs());
    return 0;
}

}

int main(int argc, char **argv) {
    if (argc == 4) return show(argv[1], argv[2], std::stof(argv[3]));
    filling();
    reading(quadratics(), 0x00010000, "TrueType");
    reading(cubics(), 0x4f54544f, "OpenType");
    shapes();
    lines();
    return nvmen::testing::finish("text");
}
