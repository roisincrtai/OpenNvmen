#pragma once

#include "bigendian.hpp"
#include "outline.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace nvmen::text {

class PostScriptShapes {
public:
    static std::optional<PostScriptShapes> read(const BigEndian &in, std::size_t at, std::size_t length);

    std::size_t glyphs() const { return letters_.count; }
    Outline outline(const BigEndian &in, std::uint32_t glyph) const;

    struct Span {
        std::size_t from = 0;
        std::size_t to = 0;
    };
    struct List {
        std::size_t count = 0;
        int offsetSize = 0;
        std::size_t offsets = 0;
        std::size_t data = 0;
        std::size_t end = 0;

        static std::optional<List> read(const BigEndian &in, std::size_t at);
        Span item(const BigEndian &in, std::size_t index) const;
    };

private:
    std::size_t part(const BigEndian &in, std::uint32_t glyph) const;

    List letters_;
    List shared_;
    std::vector<List> own_;
    std::size_t choice_ = 0;
};

}
