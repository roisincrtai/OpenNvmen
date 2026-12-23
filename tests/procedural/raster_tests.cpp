#include "../check.hpp"
#include "raster.hpp"

#include <cmath>
#include <string>

using namespace numen;
using namespace numen::procedural;
using numen::testing::check;

namespace {

void images() {
    Image image(8, 4, {0, 0, 0, 0});
    check(image.width() == 8 && image.height() == 4 && image.at(3, 2).a == 0, "a new image is clear");
    image.set(1, 1, {1, 0.5f, 0, 1});
    check(image.at(1, 1).g == 0.5f, "a pixel can be set");
    check(image.at(-1, 0).a == 0 && image.at(8, 0).a == 0, "outside the image is clear");
    image.blend(2, 2, {1, 0, 0, 1}, 0.5f);
    image.blend(2, 2, {0, 0, 1, 1}, 0.5f);
    Rgba mixed = image.at(2, 2);
    check(std::fabs(mixed.a - 0.75f) < 1e-5f && mixed.b > mixed.r, "blending lays colour over colour");
    auto bytes = image.premultiplied();
    check(bytes.size() == 8u * 4u * 4u && bytes[(1 * 8 + 1) * 4 + 1] == 128, "premultiplied bytes are ready for upload");
    check(bytes[(2 * 8 + 2) * 4 + 3] == 191, "alpha is kept in the bytes");
}

void shapes() {
    Image image(40, 40);
    Painter p(image, 0, 0, 40, 40, 10);
    p.circle({2, 2}, 0.95f, Rgba{1, 1, 1, 1});
    check(image.at(20, 20).a > 0.99f && image.at(20, 31).a < 0.01f, "a circle covers its inside only");
    float edge = image.at(29, 20).a;
    check(edge > 0.2f && edge < 0.9f, "a circle's edge is smoothed: " + std::to_string(edge));
    Image other(40, 40);
    Painter q(other, 0, 0, 40, 40, 10);
    q.rect({0.5f, 0.5f}, {3.5f, 1.5f}, 0.2f, Paint::linear({1, 0, 0, 1}, {0, 0, 1, 1}, {0.5f, 0}, {3.5f, 0}));
    check(other.at(7, 10).r > other.at(7, 10).b && other.at(33, 10).b > other.at(33, 10).r, "a gradient runs from one colour to another");
    check(other.at(20, 25).a == 0, "a rectangle stays inside its box");
    Image poly(40, 40);
    Painter t(poly, 0, 0, 40, 40, 10);
    t.polygon({{0.5f, 0.5f}, {3.5f, 0.5f}, {2, 3.5f}}, Rgba{0, 1, 0, 1});
    check(poly.at(20, 15).g > 0.99f && poly.at(3, 35).a < 0.01f, "a polygon fills its inside");
    Image line(40, 40);
    Painter l(line, 0, 0, 40, 40, 10);
    l.capsule({0.5f, 2}, {3.5f, 2}, 0.3f, Rgba{1, 1, 1, 1});
    check(line.at(20, 20).a > 0.99f && line.at(20, 26).a < 0.01f && line.at(3, 20).a > 0.5f, "a capsule has round ends");
    Image ellipse(40, 40);
    Painter e(ellipse, 0, 0, 40, 40, 10);
    e.ellipse({2, 2}, {1.8f, 0.5f}, 0, Rgba{1, 1, 1, 1});
    check(ellipse.at(36, 20).a > 0.5f && ellipse.at(20, 27).a < 0.01f, "an ellipse is wide along its first radius");
    Image ring(40, 40);
    Painter r(ring, 0, 0, 40, 40, 10);
    r.ring({2, 2}, 1.2f, 0.3f, Rgba{1, 1, 1, 1});
    check(ring.at(20, 20).a == 0 && ring.at(32, 20).a > 0.9f, "a ring is hollow");
    Image glow(40, 40);
    Painter g(glow, 0, 0, 40, 40, 10);
    g.glow({2, 2}, 1.5f, {1, 1, 0, 1}, 2);
    check(glow.at(20, 20).a > glow.at(28, 20).a && glow.at(28, 20).a > 0, "a glow fades from its centre");
    Image offset(20, 20);
    Painter o(offset, 10, 10, 10, 10, 10);
    o.circle({0.5f, 0.5f}, 2, Rgba{1, 1, 1, 1});
    check(offset.at(15, 15).a > 0.99f && offset.at(5, 5).a == 0, "a painter only draws inside its region");
}

void repeatable() {
    Image a(32, 32), b(32, 32);
    Painter pa(a, 0, 0, 32, 32, 8), pb(b, 0, 0, 32, 32, 8);
    pa.speckle({0, 0}, {4, 4}, 3, 0.1f, {1, 1, 1, 1}, 42);
    pb.speckle({0, 0}, {4, 4}, 3, 0.1f, {1, 1, 1, 1}, 42);
    check(a.checksum() == b.checksum(), "the same seed paints the same speckles");
    Image c(32, 32);
    Painter pc(c, 0, 0, 32, 32, 8);
    pc.speckle({0, 0}, {4, 4}, 3, 0.1f, {1, 1, 1, 1}, 43);
    check(a.checksum() != c.checksum(), "another seed paints other speckles");
}

void drawings() {
    Drawing d;
    d.origin = {2, 3};
    d.circle({0, 1}, 0.5f, Rgba{1, 0, 0, 1});
    d.point({-1, 0});
    d.point({1, 0});
    d.point({0, -1});
    d.fill(Rgba{0, 1, 0, 1});
    d.text("A1", {0, 0}, 1.2f, 0.08f, Rgba{1, 1, 1, 1});
    check(d.size() >= 5 && d.shapes()[0].a.x == 2 && d.shapes()[0].a.y == 2, "a drawing maps y-up points below its origin");
    Image image(40, 40);
    Painter p(image, 0, 0, 40, 40, 10);
    paint(p, d);
    check(image.at(20, 20).r > 0.99f && image.at(20, 33).g > 0.99f, "a drawing paints its shapes in order");
    Drawing m;
    m.origin = {2, 2};
    m.mirrorX = true;
    m.circle({1, 0}, 0.4f, Rgba{0, 0, 1, 1});
    Image mirrored(40, 40);
    Painter q(mirrored, 0, 0, 40, 40, 10);
    paint(q, m);
    check(mirrored.at(10, 20).b > 0.99f && mirrored.at(30, 20).a == 0, "a mirrored drawing flips left and right");
    Drawing squash;
    squash.stretch = {1.5f, 0.5f};
    squash.circle({2, -2}, 1, Rgba{1, 1, 1, 1});
    check(squash.shapes()[0].kind == ShapeKind::Ellipse && squash.shapes()[0].b.x == 1.5f, "a stretched circle becomes an ellipse");
}

void glyphs() {
    const std::string letters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZx-:/!";
    bool all = true;
    for (char letter : letters) {
        auto strokes = glyph(letter);
        bool inside = !strokes.empty();
        for (const auto &s : strokes)
            for (Vec2 p : s.points) inside = inside && p.x >= 0 && p.x <= 4.5f && p.y >= 0 && p.y <= 6.5f;
        all = all && inside;
    }
    check(all, "every letter, digit and mark has strokes inside its 4 by 6 cell");
    check(glyph('?').empty(), "an unknown letter has no strokes");
    auto first = inventedGlyph(9), again = inventedGlyph(9), other = inventedGlyph(10);
    check(first.size() >= 2 && first.size() == again.size() && first[0].points[0] == again[0].points[0], "an invented glyph comes from its seed");
    bool differs = first.size() != other.size();
    for (std::size_t i = 0; !differs && i < first.size(); ++i)
        differs = first[i].points.size() != other[i].points.size() || !(first[i].points[0] == other[i].points[0]);
    check(differs, "another seed invents another glyph");
}

}

int main() {
    images();
    shapes();
    repeatable();
    drawings();
    glyphs();
    return numen::testing::finish("procedural raster");
}
