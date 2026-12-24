#include "inscription.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace numen::effects {

namespace {

constexpr int kSteps = 28;

struct Pen {
    std::vector<Facet> facets;
    InscriptionRecipe recipe;
    float left = 0;

    Vec2 at(Vec2 p) const { return {(left + p.x) * recipe.height, p.y * recipe.height}; }

    void cut(const std::vector<Vec2> &a, const std::vector<Vec2> &middle, const std::vector<Vec2> &b) {
        for (int side = 0; side < 2; ++side) {
            const std::vector<Vec2> &edge = side == 0 ? a : b;
            const std::size_t n = middle.size();
            for (std::size_t first = 0; first + 1 < n; first += 4) {
                const std::size_t last = std::min(first + 4, n - 1), reach = std::min(last + (last + 1 < n ? 1 : 0), n - 1);
                Facet f;
                for (std::size_t k = first; k <= reach; ++k) f.outline.push_back(at(edge[k]));
                for (std::size_t k = reach + 1; k-- > first;) f.outline.push_back(at(middle[k]));
                const std::size_t k = (first + last) / 2;
                const Vec2 inward = middle[k] - edge[k];
                const float size = std::max(std::hypot(inward.x, inward.y), 1e-6f);
                const float toward = (inward.x * 0.8f - inward.y * 0.6f) / size;
                f.light = 1 - recipe.depth * (0.5f - 0.5f * toward);
                facets.push_back(f);
            }
        }
    }

    float flare(float s, float length, int start, int end) const {
        const float reach = 0.13f;
        float out = 0;
        for (const auto &[d, kind] : {std::pair{s * length, start}, std::pair{(1 - s) * length, end}})
            if (kind != 0 && d < reach) out = std::max(out, std::pow(1 - d / reach, 3.0f));
        return out * recipe.serif + 0.012f * std::pow(std::fabs(2 * s - 1), 3.0f);
    }

    void stem(Vec2 from, Vec2 to, float width, int start = 3, int end = 3) {
        std::vector<Vec2> a, m, b;
        const float length = std::hypot(to.x - from.x, to.y - from.y), lean = length / std::max(std::fabs(to.y - from.y), 0.05f);
        for (int k = 0; k <= kSteps; ++k) {
            const float s = 0.5f - 0.5f * std::cos(static_cast<float>(k) / kSteps * kPi);
            const Vec2 p = from + (to - from) * s;
            const int near = s < 0.5f ? start : end;
            const float f = flare(s, length, start, end), half = width * 0.5f * lean;
            a.push_back({p.x - half - ((near & 1) ? f : 0), p.y});
            m.push_back(p);
            b.push_back({p.x + half + ((near & 2) ? f : 0), p.y});
        }
        cut(a, m, b);
    }

    void bar(float x0, float x1, float y, float width, int start = 0, int end = 0) {
        std::vector<Vec2> a, m, b;
        for (int k = 0; k <= kSteps; ++k) {
            const float s = 0.5f - 0.5f * std::cos(static_cast<float>(k) / kSteps * kPi), x = x0 + (x1 - x0) * s;
            const int near = s < 0.5f ? start : end;
            const float f = flare(s, std::fabs(x1 - x0), start, end) * 1.5f;
            a.push_back({x, y + width * 0.5f + ((near & 1) ? f : 0)});
            m.push_back({x, y});
            b.push_back({x, y - width * 0.5f - ((near & 2) ? f : 0)});
        }
        cut(a, m, b);
    }

    void sweep(const std::function<Vec2(float)> &path, int steps, int start = 0, int end = 0) {
        std::vector<Vec2> a, m, b;
        float length = 0;
        for (int k = 0; k < steps; ++k) {
            const Vec2 d = path(static_cast<float>(k + 1) / steps) - path(static_cast<float>(k) / steps);
            length += std::hypot(d.x, d.y);
        }
        for (int k = 0; k <= steps; ++k) {
            const float s = static_cast<float>(k) / steps;
            const Vec2 p = path(s), d = path(std::min(s + 0.004f, 1.0f)) - path(std::max(s - 0.004f, 0.0f));
            const float size = std::max(std::hypot(d.x, d.y), 1e-6f), angle = std::atan2(d.y, d.x);
            const Vec2 n{-d.y / size, d.x / size};
            const float pen = std::fabs(std::sin(angle + 0.3f));
            const float half = 0.5f * (recipe.thin + (recipe.thick - recipe.thin) * pen) + 0.65f * flare(s, length, start, end);
            a.push_back(p + n * half);
            m.push_back(p);
            b.push_back(p - n * half);
        }
        cut(a, m, b);
    }

    void arc(Vec2 centre, float rx, float ry, float from, float to, int start = 0, int end = 0) {
        const float k = kPi / 180;
        sweep([=](float s) {
            const float a = (from + (to - from) * s) * k;
            return Vec2{centre.x + rx * std::cos(a), centre.y + ry * std::sin(a)};
        }, 56, start, end);
    }

    void curve(const std::vector<Vec2> &points, int start, int end) {
        sweep([&points](float s) {
            const int last = static_cast<int>(points.size()) - 1;
            const float u = std::clamp(s, 0.0f, 1.0f) * static_cast<float>(last);
            const int k = std::min(static_cast<int>(u), last - 1);
            const float t = u - static_cast<float>(k);
            const auto p = [&](int i) { return points[static_cast<std::size_t>(std::clamp(i, 0, last))]; };
            const Vec2 a = p(k - 1), b = p(k), c = p(k + 1), d = p(k + 2);
            return (b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * (t * t) + (b * 3 - a - c * 3 + d) * (t * t * t)) * 0.5f;
        }, 80, start, end);
    }

    float letter(char c) {
        const float T = recipe.thick, t = recipe.thin, half = t * 0.5f, x = 0.11f;
        switch (c) {
        case 'A':
            bar(0.22f, 0.64f, 0.34f, t);
            stem({0.07f, 0}, {0.42f, 1}, t, 3, 0);
            stem({0.4f, 1}, {0.8f, 0}, T, 0, 3);
            return 0.87f;
        case 'B':
            bar(x, 0.26f, 1 - half, t);
            bar(x, 0.28f, 0.53f, t);
            bar(x, 0.28f, half, t);
            arc({0.25f, 0.765f}, 0.2f, 0.2f, 90, -90);
            arc({0.27f, 0.285f}, 0.26f, 0.248f, 90, -90);
            stem({x, 1}, {x, 0}, T, 1, 1);
            return 0.62f;
        case 'C':
        case 'G':
            arc({0.5f, 0.5f}, 0.43f, 0.475f, 48, 312, 3, c == 'C' ? 3 : 0);
            if (c == 'C') return 0.86f;
            stem({0.8f, 0.44f}, {0.8f, 0.09f}, T, 3, 0);
            return 0.95f;
        case 'D':
            bar(x, 0.3f, 1 - half, t);
            bar(x, 0.3f, half, t);
            arc({0.29f, 0.5f}, 0.46f, 0.463f, 90, -90);
            stem({x, 1}, {x, 0}, T, 1, 1);
            return 0.86f;
        case 'E':
        case 'F':
        case 'L':
            if (c != 'L') bar(x, 0.52f, 1 - half, t, 0, 2);
            if (c != 'L') bar(x, 0.46f, 0.53f, t, 0, 3);
            if (c != 'F') bar(x, 0.55f, half, t, 0, 1);
            stem({x, 1}, {x, 0}, T, c == 'L' ? 3 : 1, c == 'F' ? 3 : 1);
            return c == 'F' ? 0.56f : 0.61f;
        case 'H':
            bar(x, 0.74f, 0.52f, t);
            stem({x, 1}, {x, 0}, T);
            stem({0.74f, 1}, {0.74f, 0}, T);
            return 0.85f;
        case 'I':
            stem({x, 1}, {x, 0}, T);
            return 0.22f;
        case 'K':
            stem({x, 1}, {x, 0}, T);
            stem({0.14f, 0.45f}, {0.58f, 1}, t, 0, 3);
            stem({0.26f, 0.6f}, {0.66f, 0}, T, 0, 3);
            return 0.72f;
        case 'M':
            stem({0.07f, 0}, {0.2f, 1}, t, 3, 1);
            stem({0.2f, 1}, {0.535f, 0}, T, 0, 0);
            stem({0.535f, 0}, {0.87f, 1}, t, 0, 0);
            stem({0.87f, 1}, {1.0f, 0}, T, 0, 3);
            return 1.08f;
        case 'N':
            stem({0.1f, 0}, {0.1f, 1}, t, 3, 1);
            stem({0.12f, 1}, {0.76f, 0}, T, 0, 0);
            stem({0.78f, 0}, {0.78f, 1}, t, 0, 3);
            return 0.88f;
        case 'O':
        case 'Q':
            arc({0.5f, 0.5f}, 0.43f, 0.468f, 20, 200);
            arc({0.5f, 0.5f}, 0.43f, 0.468f, 200, 380);
            if (c == 'Q') curve({{0.5f, 0.05f}, {0.7f, -0.1f}, {0.92f, -0.2f}, {1.12f, -0.2f}}, 0, 0);
            return 1.0f;
        case 'P':
        case 'R':
            bar(x, 0.27f, 1 - half, t);
            bar(x, 0.27f, 0.47f, t);
            arc({0.26f, 0.7165f}, 0.24f, 0.246f, 90, -90);
            if (c == 'R') stem({0.27f, 0.48f}, {0.66f, 0}, T, 0, 3);
            stem({x, 1}, {x, 0}, T, 1, 3);
            return c == 'R' ? 0.74f : 0.59f;
        case 'S':
            curve({{0.47f, 0.84f}, {0.4f, 0.93f}, {0.28f, 0.962f}, {0.15f, 0.9f}, {0.115f, 0.765f}, {0.19f, 0.63f}, {0.33f, 0.51f}, {0.46f, 0.38f}, {0.485f, 0.215f}, {0.4f, 0.08f}, {0.27f, 0.037f}, {0.15f, 0.07f}, {0.07f, 0.17f}}, 3, 3);
            return 0.58f;
        case 'T':
            bar(0.03f, 0.71f, 1 - half, t, 2, 2);
            stem({0.37f, 1}, {0.37f, 0}, T, 0, 3);
            return 0.74f;
        case 'V':
            stem({0.07f, 1}, {0.42f, 0}, T, 3, 0);
            stem({0.415f, 0}, {0.76f, 1}, t, 0, 3);
            return 0.83f;
        case 'X':
            stem({0.72f, 1}, {0.06f, 0}, t);
            stem({0.08f, 1}, {0.7f, 0}, T);
            return 0.78f;
        case 'Y':
            stem({0.68f, 1}, {0.38f, 0.47f}, t, 3, 0);
            stem({0.06f, 1}, {0.38f, 0.47f}, T, 3, 0);
            stem({0.38f, 0.5f}, {0.38f, 0}, T, 0, 3);
            return 0.74f;
        case 'Z':
            bar(0.06f, 0.62f, 1 - half, t, 2, 0);
            bar(0.06f, 0.66f, half, t, 0, 1);
            stem({0.6f, 1}, {0.08f, 0}, T, 0, 0);
            return 0.7f;
        case '.':
            stem({0.1f, 0.6f}, {0.13f, 0.45f}, T * 0.85f, 0, 0);
            return 0.22f;
        case '@': {
            arc({0.45f, 0.5f}, 0.4f, 0.42f, 0, 180);
            arc({0.45f, 0.5f}, 0.4f, 0.42f, 180, 360);
            arc({0.46f, 0.5f}, 0.19f, 0.21f, 50, 310);
            return 0.9f;
        }
        default:
            return 0.3f;
        }
    }
};

}

std::string romanised(const std::string &text) {
    std::string out;
    for (std::size_t k = 0; k < text.size(); ++k) {
        const unsigned char c = static_cast<unsigned char>(text[k]);
        if (c == 0xC2 && k + 1 < text.size() && static_cast<unsigned char>(text[k + 1]) == 0xA9) {
            out += '@';
            ++k;
        } else if (c < 0x80) {
            const char up = static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
            if (up == 'W') out += "VV";
            else out += up == 'U' ? 'V' : up == 'J' ? 'I' : up;
        }
    }
    return out;
}

std::vector<Facet> inscribe(const std::string &text, const InscriptionRecipe &recipe) {
    Pen pen;
    pen.recipe = recipe;
    for (char c : romanised(text)) pen.left += pen.letter(c) + recipe.tracking;
    return pen.facets;
}

float inscribedWidth(const std::string &text, const InscriptionRecipe &recipe) {
    Pen pen;
    pen.recipe = recipe;
    for (char c : romanised(text)) pen.left += pen.letter(c) + recipe.tracking;
    return std::max(pen.left - recipe.tracking, 0.0f) * recipe.height;
}

}
