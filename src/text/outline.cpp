#include "outline.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace nvmen::text {

namespace {

constexpr float kTolerance = 0.02f;
constexpr int kMostPieces = 64;
constexpr float kMostPixels = 8192;

struct Segment {
    Point from;
    Point to;
};

float bend(Point a, Point b, Point c) { return std::hypot(a.x - 2 * b.x + c.x, a.y - 2 * b.y + c.y); }

int pieces(float error) { return std::clamp(static_cast<int>(std::ceil(std::sqrt(error / kTolerance))), 1, kMostPieces); }

class Flattener {
public:
    explicit Flattener(const Frame &frame) : frame_(frame) {}

    std::vector<Segment> run(const Outline &outline) {
        const auto &points = outline.points();
        std::size_t at = 0;
        for (const Outline::Step step : outline.steps()) {
            switch (step) {
            case Outline::Step::Move:
                close();
                start_ = pen_ = placed(points[at++]);
                break;
            case Outline::Step::Line: line(placed(points[at++])); break;
            case Outline::Step::Quadratic:
                quadratic(placed(points[at]), placed(points[at + 1]));
                at += 2;
                break;
            case Outline::Step::Cubic:
                cubic(placed(points[at]), placed(points[at + 1]), placed(points[at + 2]));
                at += 3;
                break;
            }
        }
        close();
        return std::move(segments_);
    }

private:
    Point placed(Point p) const { return {frame_.origin.x + p.x * frame_.across, frame_.origin.y - p.y * frame_.down}; }

    void line(Point to) {
        segments_.push_back({pen_, to});
        pen_ = to;
    }

    void close() {
        if (pen_.x != start_.x || pen_.y != start_.y) line(start_);
    }

    void quadratic(Point b, Point c) {
        const Point a = pen_;
        const int count = pieces(bend(a, b, c) / 4);
        for (int i = 1; i < count; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(count), s = 1 - t;
            line({s * s * a.x + 2 * s * t * b.x + t * t * c.x, s * s * a.y + 2 * s * t * b.y + t * t * c.y});
        }
        line(c);
    }

    void cubic(Point b, Point c, Point d) {
        const Point a = pen_;
        const int count = pieces(0.75f * std::max(bend(a, b, c), bend(b, c, d)));
        for (int i = 1; i < count; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(count), s = 1 - t;
            const float wa = s * s * s, wb = 3 * s * s * t, wc = 3 * s * t * t, wd = t * t * t;
            line({wa * a.x + wb * b.x + wc * c.x + wd * d.x, wa * a.y + wb * b.y + wc * c.y + wd * d.y});
        }
        line(d);
    }

    Frame frame_;
    Point start_;
    Point pen_;
    std::vector<Segment> segments_;
};

class Sheet {
public:
    Sheet(int width, int height) : width_(static_cast<std::size_t>(width)), height_(height), cells_((width_ + 1) * static_cast<std::size_t>(height), 0.0f) {}

    void add(Point a, Point b) {
        if (a.y == b.y) return;
        const float way = a.y < b.y ? 1.0f : -1.0f;
        if (a.y > b.y) std::swap(a, b);
        const float slope = (b.x - a.x) / (b.y - a.y);
        const int last = std::min(height_ - 1, static_cast<int>(std::ceil(b.y)) - 1);
        for (int row = std::max(0, static_cast<int>(a.y)); row <= last; ++row) {
            const float top = std::max(a.y, static_cast<float>(row)), bottom = std::min(b.y, static_cast<float>(row + 1));
            if (bottom > top) across(row, a.x + (top - a.y) * slope, a.x + (bottom - a.y) * slope, (bottom - top) * way);
        }
    }

    std::vector<std::uint8_t> alpha() const {
        std::vector<std::uint8_t> out;
        out.reserve(width_ * static_cast<std::size_t>(height_));
        for (std::size_t row = 0; row < static_cast<std::size_t>(height_); ++row) {
            float total = 0;
            for (std::size_t x = 0; x < width_; ++x) {
                total += cells_[row * (width_ + 1) + x];
                out.push_back(static_cast<std::uint8_t>(std::lround(std::min(std::fabs(total), 1.0f) * 255)));
            }
        }
        return out;
    }

private:
    void across(int row, float from, float to, float height) {
        if (from > to) std::swap(from, to);
        const float limit = static_cast<float>(width_);
        from = std::clamp(from, 0.0f, limit);
        to = std::clamp(to, 0.0f, limit);
        const auto first = std::min(static_cast<std::size_t>(from), width_ - 1);
        if (to <= static_cast<float>(first + 1)) return put(row, first, height, (from + to) / 2);
        const float share = height / (to - from);
        float left = from;
        for (std::size_t x = first; left < to && x < width_; ++x) {
            const float right = std::min(to, static_cast<float>(x + 1));
            put(row, x, (right - left) * share, (left + right) / 2);
            left = right;
        }
    }

    void put(int row, std::size_t x, float height, float middle) {
        float *cell = &cells_[static_cast<std::size_t>(row) * (width_ + 1) + x];
        const float beyond = height * (middle - static_cast<float>(x));
        cell[0] += height - beyond;
        cell[1] += beyond;
    }

    std::size_t width_;
    int height_;
    std::vector<float> cells_;
};

}

void Outline::move(Point to) {
    steps_.push_back(Step::Move);
    points_.push_back(to);
}

void Outline::line(Point to) {
    steps_.push_back(Step::Line);
    points_.push_back(to);
}

void Outline::quadratic(Point bend, Point to) {
    steps_.push_back(Step::Quadratic);
    points_.insert(points_.end(), {bend, to});
}

void Outline::cubic(Point first, Point second, Point to) {
    steps_.push_back(Step::Cubic);
    points_.insert(points_.end(), {first, second, to});
}

std::size_t Outline::contours() const { return static_cast<std::size_t>(std::ranges::count(steps_, Step::Move)); }

std::uint8_t Coverage::at(int x, int y) const {
    if (x < left || y < top || x >= left + width || y >= top + height) return 0;
    return alpha[static_cast<std::size_t>(y - top) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x - left)];
}

Coverage cover(const Outline &outline, const Frame &frame) {
    Coverage result;
    if (!(frame.across > 0) || !(frame.down > 0)) return result;
    const std::vector<Segment> segments = Flattener(frame).run(outline);
    if (segments.empty()) return result;
    Point low = segments[0].from, high = low;
    for (const Segment &segment : segments) {
        low = {std::min(low.x, segment.to.x), std::min(low.y, segment.to.y)};
        high = {std::max(high.x, segment.to.x), std::max(high.y, segment.to.y)};
    }
    const Point corner{std::floor(low.x), std::floor(low.y)};
    const float width = std::ceil(high.x) - corner.x, height = std::ceil(high.y) - corner.y;
    if (!(width >= 1) || !(height >= 1) || width > kMostPixels || height > kMostPixels) return result;
    Sheet sheet(static_cast<int>(width), static_cast<int>(height));
    for (const Segment &segment : segments) {
        sheet.add({segment.from.x - corner.x, segment.from.y - corner.y}, {segment.to.x - corner.x, segment.to.y - corner.y});
    }
    return {static_cast<int>(corner.x), static_cast<int>(corner.y), static_cast<int>(width), static_cast<int>(height), sheet.alpha()};
}

}
