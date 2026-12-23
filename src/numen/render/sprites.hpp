#pragma once

#include "math.hpp"
#include "raster.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace numen::render {

inline constexpr int kSpriteFloats = 8;
inline constexpr int kSpriteVertices = 6;

struct AtlasFrame {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
};

class Atlas {
public:
    Atlas(int width, int height, int padding = 2);

    int add(int width, int height);
    procedural::Painter painter(int frame, float scale);
    void paint(int frame, float scale, const procedural::Drawing &drawing);
    void extrude(int frame);
    void dropImage();
    const AtlasFrame &frame(int index) const { return frames_[static_cast<std::size_t>(index)]; }
    int frames() const { return static_cast<int>(frames_.size()); }
    int white() const { return white_; }
    int width() const { return image_.width(); }
    int height() const { return image_.height(); }
    procedural::Image &image() { return image_; }
    const procedural::Image &image() const { return image_; }
    std::vector<std::uint8_t> bytes() const { return image_.premultiplied(); }

private:
    void finish(AtlasFrame &frame) const;

    procedural::Image image_;
    std::vector<AtlasFrame> frames_;
    int padding_;
    int shelfX_ = 0;
    int shelfY_ = 0;
    int shelfHeight_ = 0;
    int white_ = -1;
};

struct Sprite {
    int frame = 0;
    Vec2 position;
    Vec2 size{1, 1};
    Vec2 pivot{0.5f, 0.5f};
    float rotation = 0;
    bool flipX = false;
    bool flipY = false;
    procedural::Rgba colour{1, 1, 1, 1};
};

class SpriteBatch {
public:
    void clear() { vertices_.clear(); }
    void add(const Atlas &atlas, const Sprite &sprite);
    void quad(const Atlas &atlas, int frame, const std::array<Vec2, 4> &corners, procedural::Rgba colour);
    void rect(const Atlas &atlas, int frame, Vec2 low, Vec2 high, procedural::Rgba colour);
    void append(const SpriteBatch &other) { vertices_.insert(vertices_.end(), other.vertices_.begin(), other.vertices_.end()); }
    float *extend(std::size_t quads) {
        std::size_t at = vertices_.size();
        vertices_.resize(at + quads * kSpriteFloats * kSpriteVertices);
        return vertices_.data() + at;
    }
    void keep(std::size_t quads) { vertices_.resize(std::min(vertices_.size(), quads * kSpriteFloats * kSpriteVertices)); }
    float *writable() { return vertices_.data(); }
    void reserve(std::size_t quads) { vertices_.reserve(vertices_.size() + quads * kSpriteFloats * kSpriteVertices); }
    void gradient(const Atlas &atlas, Vec2 low, Vec2 high, procedural::Rgba bottom, procedural::Rgba top);
    void line(const Atlas &atlas, int frame, Vec2 a, Vec2 b, float width, procedural::Rgba colour);
    std::size_t quads() const { return vertices_.size() / (kSpriteFloats * kSpriteVertices); }
    const std::vector<float> &vertices() const { return vertices_; }
    const float *data() const { return vertices_.data(); }
    std::size_t floats() const { return vertices_.size(); }

private:
    void vertex(Vec2 p, float u, float v, procedural::Rgba c);

    std::vector<float> vertices_;
};

void copySprites(const SpriteBatch &batch, float *out);

struct Follow {
    float lookAhead = 2.5f;
    float lookUp = 1.2f;
    float smoothing = 0.18f;
    float verticalSmoothing = 0.28f;
    float aheadSmoothing = 0.6f;
    Vec2 deadZone{0.6f, 1.2f};
};

class Camera2D {
public:
    Vec2 centre;
    float height = 15;
    Vec2 low{-1e9f, -1e9f};
    Vec2 high{1e9f, 1e9f};
    Follow follow;

    void snap(Vec2 target, float aspect);
    void track(Vec2 target, Vec2 velocity, bool grounded, float dt, float aspect);
    void shake(float amount);
    void settle(float dt);
    Vec2 shown() const;
    std::array<float, 6> transform(float aspect, Vec2 parallax = {1, 1}, Vec2 anchor = {0, 0}) const;
    Vec2 viewLow(float aspect, Vec2 parallax = {1, 1}) const;
    Vec2 viewHigh(float aspect, Vec2 parallax = {1, 1}) const;
    Vec2 toWorld(Vec2 ndc, float aspect) const;
    float ahead() const { return ahead_; }

private:
    void clamp(float aspect);

    Vec2 focus_;
    float ahead_ = 0;
    float trauma_ = 0;
    float clock_ = 0;
    float floorY_ = 0;
    bool started_ = false;
};

struct TileLayer {
    int columns = 0;
    int rows = 0;
    float size = 1;
    std::vector<int> frames;

    TileLayer() = default;
    TileLayer(int columns, int rows, float size);
    int at(int column, int row) const;
    void set(int column, int row, int frame);
    std::size_t draw(SpriteBatch &batch, const Atlas &atlas, Vec2 low, Vec2 high, procedural::Rgba tint = {1, 1, 1, 1}) const;
};

struct Particle {
    Vec2 position;
    Vec2 velocity;
    float age = 0;
    float life = 1;
    float size = 0.2f;
    float endSize = 0;
    float rotation = 0;
    float spin = 0;
    float gravity = 0;
    float drag = 0;
    int frame = 0;
    procedural::Rgba colour{1, 1, 1, 1};
    procedural::Rgba endColour{1, 1, 1, 0};
};

struct Burst {
    int count = 8;
    Vec2 position;
    Vec2 velocity;
    Vec2 spread{2, 2};
    float life = 0.6f;
    float lifeSpread = 0.3f;
    float size = 0.2f;
    float endSize = 0;
    float gravity = 0;
    float drag = 0;
    float spin = 0;
    int frame = 0;
    procedural::Rgba colour{1, 1, 1, 1};
    procedural::Rgba endColour{1, 1, 1, 0};
};

class Particles2D {
public:
    explicit Particles2D(std::size_t capacity = 2048, std::uint32_t seed = 1);

    void emit(const Particle &particle);
    void burst(const Burst &burst);
    void update(float dt);
    std::size_t draw(SpriteBatch &batch, const Atlas &atlas) const;
    std::size_t live() const { return particles_.size(); }
    const std::vector<Particle> &particles() const { return particles_; }
    void clear() { particles_.clear(); }
    float random();

private:
    std::vector<Particle> particles_;
    std::size_t capacity_;
    std::uint32_t state_;
};

}
