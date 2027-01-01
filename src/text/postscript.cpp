#include "postscript.hpp"

#include <array>
#include <cmath>
#include <utility>

namespace nvmen::text {

namespace {

constexpr int kMostCalls = 10;
constexpr std::size_t kMostNumbers = 192;
constexpr std::size_t kMostPoints = 65536;
constexpr std::size_t kMostSteps = 1 << 18;

enum DictKey : int { kLetters = 17, kPrivate = 18, kRoutines = 19, kParts = 0x0c24, kChoice = 0x0c25 };

enum Step : int {
    kHorizontalStems = 1, kVerticalStems = 3, kMoveDown = 4, kLine = 5, kLineAcross = 6, kLineDown = 7, kCurve = 8, kCall = 10, kReturn = 11, kMore = 12,
    kDone = 14, kHorizontalStemsMasked = 18, kHintMask = 19, kCounterMask = 20, kMove = 21, kMoveAcross = 22, kVerticalStemsMasked = 23, kCurvesLine = 24,
    kLinesCurve = 25, kCurvesDown = 26, kCurvesAcross = 27, kShort = 28, kCallShared = 29, kCurvesFromDown = 30, kCurvesFromAcross = 31,
    kFlexAcross = 0x0c22, kFlex = 0x0c23, kFlexAcrossOnce = 0x0c24, kFlexOnce = 0x0c25
};

using List = PostScriptShapes::List;
using Span = PostScriptShapes::Span;

class Pen {
public:
    Pen(const BigEndian &in, const List &shared, const List &own) : in_(in), shared_(shared), own_(own) {}

    void run(Span code, int depth) {
        std::size_t at = code.from;
        while (!done_ && at < code.to && points_ < kMostPoints && ++steps_ < kMostSteps) {
            const int first = in_.u8(at++);
            if (first >= 32 || first == kShort) {
                push(number(first, at));
                continue;
            }
            const int step = first == kMore ? 0x0c00 | in_.u8(at++) : first;
            switch (step) {
            case kHorizontalStems:
            case kVerticalStems:
            case kHorizontalStemsMasked:
            case kVerticalStemsMasked: stems_ += count_ / 2; count_ = 0; break;
            case kHintMask:
            case kCounterMask:
                stems_ += count_ / 2;
                count_ = 0;
                at += (stems_ + 7) / 8;
                break;
            case kMove: if (count_ >= 2) move(last(2), last(1)); count_ = 0; break;
            case kMoveAcross: if (count_ >= 1) move(last(1), 0); count_ = 0; break;
            case kMoveDown: if (count_ >= 1) move(0, last(1)); count_ = 0; break;
            case kCall:
            case kCallShared: {
                const List &routines = step == kCall ? own_ : shared_;
                if (count_ == 0 || depth >= kMostCalls) { done_ = true; break; }
                const int bias = routines.count < 1240 ? 107 : routines.count < 33900 ? 1131 : 32768;
                const int index = static_cast<int>(numbers_[--count_]) + bias;
                if (index < 0 || static_cast<std::size_t>(index) >= routines.count) { done_ = true; break; }
                run(routines.item(in_, static_cast<std::size_t>(index)), depth + 1);
                break;
            }
            case kReturn: return;
            case kDone: done_ = true; break;
            default: draw(step); count_ = 0; break;
            }
        }
    }

    Outline take() { return std::move(outline_); }

private:
    float number(int first, std::size_t &at) {
        if (first == kShort) {
            at += 2;
            return in_.i16(at - 2);
        }
        if (first <= 246) return static_cast<float>(first - 139);
        if (first <= 250) return static_cast<float>((first - 247) * 256 + in_.u8(at++) + 108);
        if (first <= 254) return static_cast<float>(-(first - 251) * 256 - in_.u8(at++) - 108);
        at += 4;
        return static_cast<float>(static_cast<std::int32_t>(in_.u32(at - 4))) / 65536.0f;
    }

    void push(float value) {
        if (count_ < kMostNumbers) numbers_[count_++] = value;
    }
    float last(std::size_t back) const { return numbers_[count_ - back]; }
    float at(std::size_t index) const { return index < count_ ? numbers_[index] : 0; }

    void move(float dx, float dy) {
        pen_ = {pen_.x + dx, pen_.y + dy};
        outline_.move(pen_);
        ++points_;
    }

    void line(float dx, float dy) {
        if (outline_.empty()) move(0, 0);
        pen_ = {pen_.x + dx, pen_.y + dy};
        outline_.line(pen_);
        ++points_;
    }

    void curve(float dx1, float dy1, float dx2, float dy2, float dx3, float dy3) {
        if (outline_.empty()) move(0, 0);
        const Point first{pen_.x + dx1, pen_.y + dy1}, second{first.x + dx2, first.y + dy2};
        pen_ = {second.x + dx3, second.y + dy3};
        outline_.cubic(first, second, pen_);
        points_ += 3;
    }

    void straight(bool across, std::size_t from, std::size_t to) {
        for (std::size_t i = from; i < to; ++i, across = !across) across ? line(at(i), 0) : line(0, at(i));
    }

    void turning(bool across) {
        std::size_t i = 0;
        for (; i + 4 <= count_; i += 4, across = !across) {
            const float rest = count_ - i == 5 ? at(i + 4) : 0;
            if (across) curve(at(i), 0, at(i + 1), at(i + 2), rest, at(i + 3));
            else curve(0, at(i), at(i + 1), at(i + 2), at(i + 3), rest);
        }
    }

    void draw(int step) {
        std::size_t i = 0;
        switch (step) {
        case kLine:
            for (; i + 2 <= count_; i += 2) line(at(i), at(i + 1));
            break;
        case kLineAcross: straight(true, 0, count_); break;
        case kLineDown: straight(false, 0, count_); break;
        case kCurve:
        case kCurvesLine:
            for (; i + 6 <= count_; i += 6) curve(at(i), at(i + 1), at(i + 2), at(i + 3), at(i + 4), at(i + 5));
            if (step == kCurvesLine && i + 2 <= count_) line(at(i), at(i + 1));
            break;
        case kLinesCurve:
            for (; i + 8 <= count_; i += 2) line(at(i), at(i + 1));
            if (i + 6 <= count_) curve(at(i), at(i + 1), at(i + 2), at(i + 3), at(i + 4), at(i + 5));
            break;
        case kCurvesDown: {
            float aside = count_ % 4 == 1 ? at(i++) : 0;
            for (; i + 4 <= count_; i += 4, aside = 0) curve(aside, at(i), at(i + 1), at(i + 2), 0, at(i + 3));
            break;
        }
        case kCurvesAcross: {
            float aside = count_ % 4 == 1 ? at(i++) : 0;
            for (; i + 4 <= count_; i += 4, aside = 0) curve(at(i), aside, at(i + 1), at(i + 2), at(i + 3), 0);
            break;
        }
        case kCurvesFromDown: turning(false); break;
        case kCurvesFromAcross: turning(true); break;
        case kFlexAcross:
            curve(at(0), 0, at(1), at(2), at(3), 0);
            curve(at(4), 0, at(5), -at(2), at(6), 0);
            break;
        case kFlex:
            curve(at(0), at(1), at(2), at(3), at(4), at(5));
            curve(at(6), at(7), at(8), at(9), at(10), at(11));
            break;
        case kFlexAcrossOnce:
            curve(at(0), at(1), at(2), at(3), at(4), 0);
            curve(at(5), 0, at(6), at(7), at(8), -(at(1) + at(3) + at(7)));
            break;
        case kFlexOnce: {
            const float dx = at(0) + at(2) + at(4) + at(6) + at(8), dy = at(1) + at(3) + at(5) + at(7) + at(9);
            const bool across = std::fabs(dx) > std::fabs(dy);
            curve(at(0), at(1), at(2), at(3), at(4), at(5));
            curve(at(6), at(7), at(8), at(9), across ? at(10) : -dx, across ? -dy : at(10));
            break;
        }
        default: done_ = true; break;
        }
    }

    const BigEndian &in_;
    const List &shared_;
    const List &own_;
    std::array<float, kMostNumbers> numbers_{};
    std::size_t count_ = 0;
    std::size_t stems_ = 0;
    std::size_t points_ = 0;
    std::size_t steps_ = 0;
    Point pen_;
    bool done_ = false;
    Outline outline_;
};

struct Keys {
    std::size_t letters = 0;
    std::size_t privateAt = 0;
    std::size_t privateLength = 0;
    std::size_t parts = 0;
    std::size_t choice = 0;
    std::size_t routines = 0;
};

Keys keysOf(const BigEndian &in, Span place) {
    Keys found;
    std::array<std::size_t, 2> numbers{};
    const auto push = [&](int value) { numbers = {numbers[1], static_cast<std::size_t>(value < 0 ? 0 : value)}; };
    for (std::size_t at = place.from; at < place.to;) {
        const int first = in.u8(at++);
        if (first == 30) {
            while (at < place.to) {
                const int pair = in.u8(at++);
                if ((pair & 15) == 15 || pair >> 4 == 15) break;
            }
            push(0);
        } else if (first == 28) {
            push(in.i16(at));
            at += 2;
        } else if (first == 29) {
            push(static_cast<std::int32_t>(in.u32(at)));
            at += 4;
        } else if (first >= 32 && first <= 246) {
            push(first - 139);
        } else if (first >= 247 && first <= 250) {
            push((first - 247) * 256 + in.u8(at++) + 108);
        } else if (first >= 251 && first <= 254) {
            push(-(first - 251) * 256 - in.u8(at++) - 108);
        } else {
            switch (first == 12 ? 0x0c00 | in.u8(at++) : first) {
            case kLetters: found.letters = numbers[1]; break;
            case kPrivate: found.privateLength = numbers[0]; found.privateAt = numbers[1]; break;
            case kRoutines: found.routines = numbers[1]; break;
            case kParts: found.parts = numbers[1]; break;
            case kChoice: found.choice = numbers[1]; break;
            default: break;
            }
            numbers = {};
        }
    }
    return found;
}

List routinesOf(const BigEndian &in, std::size_t base, const Keys &keys) {
    if (keys.privateLength == 0 || !in.has(base + keys.privateAt, keys.privateLength)) return {};
    const std::size_t at = base + keys.privateAt;
    const Keys own = keysOf(in, {at, at + keys.privateLength});
    return own.routines == 0 ? List{} : List::read(in, at + own.routines).value_or(List{});
}

}

std::optional<PostScriptShapes::List> PostScriptShapes::List::read(const BigEndian &in, std::size_t at) {
    if (!in.has(at, 2)) return std::nullopt;
    List found;
    found.count = in.u16(at);
    found.end = at + 2;
    if (found.count == 0) return found;
    found.offsetSize = in.u8(at + 2);
    if (found.offsetSize < 1 || found.offsetSize > 4) return std::nullopt;
    found.offsets = at + 3;
    const std::size_t size = static_cast<std::size_t>(found.offsetSize);
    if (!in.has(found.offsets, (found.count + 1) * size)) return std::nullopt;
    found.data = found.offsets + (found.count + 1) * size - 1;
    found.end = found.data + in.sized(found.offsets + found.count * size, found.offsetSize);
    return found.end <= in.size() ? std::optional(found) : std::nullopt;
}

PostScriptShapes::Span PostScriptShapes::List::item(const BigEndian &in, std::size_t index) const {
    if (index >= count) return {};
    const std::size_t size = static_cast<std::size_t>(offsetSize);
    const Span span{data + in.sized(offsets + index * size, offsetSize), data + in.sized(offsets + (index + 1) * size, offsetSize)};
    return span.from <= span.to && span.to <= end ? span : Span{};
}

std::optional<PostScriptShapes> PostScriptShapes::read(const BigEndian &in, std::size_t at, std::size_t length) {
    if (length < 4 || !in.has(at, length) || in.u8(at) != 1) return std::nullopt;
    const auto names = List::read(in, at + in.u8(at + 2));
    const auto tops = names ? List::read(in, names->end) : std::nullopt;
    const auto words = tops ? List::read(in, tops->end) : std::nullopt;
    const auto shared = words ? List::read(in, words->end) : std::nullopt;
    if (!shared || tops->count == 0) return std::nullopt;
    const Keys top = keysOf(in, tops->item(in, 0));
    const auto letters = top.letters == 0 ? std::nullopt : List::read(in, at + top.letters);
    if (!letters || letters->count == 0) return std::nullopt;
    PostScriptShapes shapes;
    shapes.letters_ = *letters;
    shapes.shared_ = *shared;
    if (top.parts == 0) {
        shapes.own_.push_back(routinesOf(in, at, top));
        return shapes;
    }
    const auto parts = List::read(in, at + top.parts);
    if (!parts || parts->count == 0 || top.choice == 0) return std::nullopt;
    for (std::size_t i = 0; i < parts->count; ++i) shapes.own_.push_back(routinesOf(in, at, keysOf(in, parts->item(in, i))));
    shapes.choice_ = at + top.choice;
    return shapes;
}

std::size_t PostScriptShapes::part(const BigEndian &in, std::uint32_t glyph) const {
    if (choice_ == 0) return 0;
    if (in.u8(choice_) == 0) return in.u8(choice_ + 1 + glyph);
    std::size_t low = 0, high = in.u16(choice_ + 1);
    while (low + 1 < high) {
        const std::size_t middle = (low + high) / 2;
        if (in.u16(choice_ + 3 + 3 * middle) <= glyph) low = middle;
        else high = middle;
    }
    return in.u8(choice_ + 3 + 3 * low + 2);
}

Outline PostScriptShapes::outline(const BigEndian &in, std::uint32_t glyph) const {
    if (glyph >= letters_.count) return {};
    const std::size_t which = part(in, glyph);
    const List none;
    Pen pen(in, shared_, which < own_.size() ? own_[which] : none);
    pen.run(letters_.item(in, glyph), 0);
    return pen.take();
}

}
