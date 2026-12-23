#include "hud.hpp"

#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>

namespace numen::games {

namespace {

using Glyph = std::array<const char *, 7>;

const std::map<char, Glyph> &font() {
    static const std::map<char, Glyph> glyphs = {
        {'A', {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
        {'B', {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
        {'C', {".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."}},
        {'D', {"####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."}},
        {'E', {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
        {'F', {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}},
        {'G', {".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"}},
        {'H', {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
        {'I', {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
        {'J', {"..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."}},
        {'K', {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}},
        {'L', {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}},
        {'M', {"#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"}},
        {'N', {"#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#"}},
        {'O', {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
        {'P', {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}},
        {'Q', {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}},
        {'R', {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
        {'S', {".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
        {'T', {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
        {'U', {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
        {'V', {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
        {'W', {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."}},
        {'X', {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}},
        {'Y', {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."}},
        {'Z', {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"}},
        {'0', {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
        {'1', {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
        {'2', {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}},
        {'3', {"####.", "....#", "....#", ".###.", "....#", "....#", "####."}},
        {'4', {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
        {'5', {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
        {'6', {".###.", "#....", "#....", "####.", "#...#", "#...#", ".###."}},
        {'7', {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."}},
        {'8', {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
        {'9', {".###.", "#...#", "#...#", ".####", "....#", "....#", ".###."}},
        {':', {".....", "..#..", "..#..", ".....", "..#..", "..#..", "....."}},
        {'.', {".....", ".....", ".....", ".....", ".....", "..#..", "..#.."}},
        {',', {".....", ".....", ".....", ".....", "..#..", "..#..", ".#..."}},
        {'/', {"....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."}},
        {'-', {".....", ".....", ".....", ".###.", ".....", ".....", "....."}},
        {'+', {".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."}},
        {'!', {"..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."}},
        {'?', {".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."}},
        {'\'', {"..#..", "..#..", ".#...", ".....", ".....", ".....", "....."}},
        {'%', {"##..#", "##..#", "...#.", "..#..", ".#...", "#..##", "#..##"}},
        {'<', {"...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."}},
        {'>', {".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."}},
        {'x', {".....", ".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#"}},
        {'*', {".....", "#.#.#", ".###.", "#####", ".###.", "#.#.#", "....."}},
    };
    return glyphs;
}

void flat(render::MeshData &mesh, Vec2 low, Vec2 high, float z, Vec3 colour) {
    auto base = static_cast<std::uint32_t>(mesh.vertexCount());
    for (Vec2 p : {low, Vec2{high.x, low.y}, high, Vec2{low.x, high.y}}) {
        render::Vertex v;
        v.position = {p.x, p.y, z};
        v.normal = {0, 0, 1};
        v.albedo = colour;
        v.roughness = 1;
        v.sunlight = 0;
        v.occlusion = 0;
        mesh.add(v);
    }
    mesh.triangle(base, base + 1, base + 2);
    mesh.triangle(base, base + 2, base + 3);
}

}

float textWidth(const std::string &text, float size) {
    float cell = size / 7;
    return text.empty() ? 0 : (static_cast<float>(text.size()) * 6 - 1) * cell;
}

void addText(render::MeshData &mesh, const std::string &text, Vec2 at, float size, float align, Vec3 colour) {
    float cell = size / 7;
    float x = at.x - textWidth(text, size) * align;
    const auto &glyphs = font();
    for (char raw : text) {
        char c = raw == 'x' || raw == '*' ? raw : static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
        auto found = glyphs.find(c);
        if (found != glyphs.end()) {
            for (int row = 0; row < 7; ++row) {
                const char *line = found->second[static_cast<std::size_t>(row)];
                for (int column = 0; column < 5; ++column) {
                    if (line[column] != '#') continue;
                    Vec2 low{x + static_cast<float>(column) * cell, at.y + static_cast<float>(6 - row) * cell};
                    flat(mesh, low + Vec2{cell * 0.06f, cell * 0.06f}, low + Vec2{cell * 0.94f, cell * 0.94f}, 0.001f, colour);
                }
            }
        }
        x += 6 * cell;
    }
}

void addPanel(render::MeshData &mesh, Vec2 low, Vec2 high, Vec3 colour) { flat(mesh, low, high, -0.002f, colour); }

void addBar(render::MeshData &mesh, Vec2 low, Vec2 high, float fill, Vec3 colour, Vec3 back) {
    fill = std::fmin(std::fmax(fill, 0.0f), 1.0f);
    flat(mesh, low, high, -0.001f, back);
    if (fill > 0) flat(mesh, low, Vec2{low.x + (high.x - low.x) * fill, high.y}, 0.0f, colour);
}

void addArrow(render::MeshData &mesh, Vec2 centre, float size, float angle, Vec3 colour) {
    float c = std::cos(angle), s = std::sin(angle);
    auto turn = [&](float x, float y) { return Vec3{centre.x + x * c - y * s, centre.y + x * s + y * c, 0.001f}; };
    const Vec3 points[4] = {turn(0, size), turn(-size * 0.6f, -size * 0.7f), turn(0, -size * 0.35f), turn(size * 0.6f, -size * 0.7f)};
    auto base = static_cast<std::uint32_t>(mesh.vertexCount());
    for (Vec3 p : points) {
        render::Vertex v;
        v.position = p;
        v.normal = {0, 0, 1};
        v.albedo = colour;
        v.roughness = 1;
        v.sunlight = 0;
        v.occlusion = 0;
        mesh.add(v);
    }
    mesh.triangle(base, base + 1, base + 2);
    mesh.triangle(base, base + 2, base + 3);
}

Transform hudPlacement(const render::Camera &camera, float distance) {
    Vec3 forward = camera.forward();
    Vec3 right = camera.right();
    Vec3 up = camera.trueUp();
    float m00 = right.x, m01 = up.x, m02 = -forward.x;
    float m10 = right.y, m11 = up.y, m12 = -forward.y;
    float m20 = right.z, m21 = up.z, m22 = -forward.z;
    float trace = m00 + m11 + m22;
    Quat q;
    if (trace > 0) {
        float s = std::sqrt(trace + 1) * 2;
        q = {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s};
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1 + m00 - m11 - m22) * 2;
        q = {0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    } else if (m11 > m22) {
        float s = std::sqrt(1 + m11 - m00 - m22) * 2;
        q = {(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s};
    } else {
        float s = std::sqrt(1 + m22 - m00 - m11) * 2;
        q = {(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s};
    }
    float half = std::tan(camera.verticalFov * 0.5f) * distance;
    Transform t;
    t.position = camera.position + forward * distance;
    t.rotation = q.normalized();
    t.scale = {half, half, half};
    return t;
}

std::string clock(float seconds) {
    int whole = static_cast<int>(std::fmax(seconds, 0.0f));
    char text[16];
    std::snprintf(text, sizeof text, "%d:%02d", whole / 60, whole % 60);
    return text;
}

std::string padded(long value, int digits) {
    char text[32];
    std::snprintf(text, sizeof text, "%0*ld", digits, value);
    return text;
}

}
