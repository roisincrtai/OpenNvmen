#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nvmen::text {

struct Point {
    float x = 0;
    float y = 0;
};

class Outline {
public:
    enum class Step : std::uint8_t { Move, Line, Quadratic, Cubic };

    void move(Point to);
    void line(Point to);
    void quadratic(Point bend, Point to);
    void cubic(Point first, Point second, Point to);

    bool empty() const { return steps_.empty(); }
    std::size_t contours() const;
    const std::vector<Step> &steps() const { return steps_; }
    const std::vector<Point> &points() const { return points_; }

private:
    std::vector<Step> steps_;
    std::vector<Point> points_;
};

struct Frame {
    float across = 1;
    float down = 1;
    Point origin{};
};

struct Coverage {
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> alpha;

    bool empty() const { return alpha.empty(); }
    std::uint8_t at(int x, int y) const;
};

Coverage cover(const Outline &outline, const Frame &frame);

}
