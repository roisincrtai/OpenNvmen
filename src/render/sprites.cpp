#include "sprites.hpp"

#include <algorithm>
#include <cmath>

namespace numen::render {

using procedural::Rgba;

Atlas::Atlas(int width, int height, int padding) : image_(width, height), padding_(std::max(padding, 0)) {
    white_ = add(4, 4);
    AtlasFrame &f = frames_[static_cast<std::size_t>(white_)];
    for (int y = f.y - padding_; y < f.y + f.height + padding_; ++y)
        for (int x = f.x - padding_; x < f.x + f.width + padding_; ++x) image_.set(x, y, {1, 1, 1, 1});
    f.u0 = (static_cast<float>(f.x) + 1.5f) / static_cast<float>(image_.width());
    f.v0 = (static_cast<float>(f.y) + 1.5f) / static_cast<float>(image_.height());
    f.u1 = (static_cast<float>(f.x) + 2.5f) / static_cast<float>(image_.width());
    f.v1 = (static_cast<float>(f.y) + 2.5f) / static_cast<float>(image_.height());
}

void Atlas::finish(AtlasFrame &f) const {
    float w = static_cast<float>(image_.width()), h = static_cast<float>(image_.height());
    f.u0 = static_cast<float>(f.x) / w;
    f.v0 = static_cast<float>(f.y) / h;
    f.u1 = static_cast<float>(f.x + f.width) / w;
    f.v1 = static_cast<float>(f.y + f.height) / h;
}

int Atlas::add(int width, int height) {
    int w = width + padding_ * 2, h = height + padding_ * 2;
    if (shelfX_ + w > image_.width()) {
        shelfX_ = 0;
        shelfY_ += shelfHeight_;
        shelfHeight_ = 0;
    }
    if (shelfY_ + h > image_.height() || w > image_.width()) return -1;
    AtlasFrame f;
    f.x = shelfX_ + padding_;
    f.y = shelfY_ + padding_;
    f.width = width;
    f.height = height;
    finish(f);
    shelfX_ += w;
    shelfHeight_ = std::max(shelfHeight_, h);
    frames_.push_back(f);
    return static_cast<int>(frames_.size()) - 1;
}

procedural::Painter Atlas::painter(int index, float scale) {
    const AtlasFrame &f = frames_[static_cast<std::size_t>(index)];
    return procedural::Painter(image_, f.x, f.y, f.width, f.height, scale);
}

void Atlas::paint(int index, float scale, const procedural::Drawing &drawing) {
    if (index < 0 || index >= frames()) return;
    procedural::Painter p = painter(index, scale);
    procedural::paint(p, drawing);
}

void Atlas::extrude(int index) {
    if (index < 0 || index >= frames()) return;
    const AtlasFrame &f = frames_[static_cast<std::size_t>(index)];
    for (int y = f.y - padding_; y < f.y + f.height + padding_; ++y) {
        for (int x = f.x - padding_; x < f.x + f.width + padding_; ++x) {
            if (x >= f.x && x < f.x + f.width && y >= f.y && y < f.y + f.height) continue;
            int sx = std::clamp(x, f.x, f.x + f.width - 1), sy = std::clamp(y, f.y, f.y + f.height - 1);
            image_.set(x, y, image_.at(sx, sy));
        }
    }
}

void Atlas::dropImage() { image_ = procedural::Image(); }

void SpriteBatch::vertex(Vec2 p, float u, float v, Rgba c) {
    float a = std::clamp(c.a, 0.0f, 1.0f);
    vertices_.insert(vertices_.end(), {p.x, p.y, u, v, c.r * a, c.g * a, c.b * a, a});
}

void SpriteBatch::quad(const Atlas &atlas, int index, const std::array<Vec2, 4> &k, Rgba c) {
    const AtlasFrame &f = atlas.frame(index);
    vertex(k[0], f.u0, f.v1, c);
    vertex(k[1], f.u1, f.v1, c);
    vertex(k[2], f.u1, f.v0, c);
    vertex(k[0], f.u0, f.v1, c);
    vertex(k[2], f.u1, f.v0, c);
    vertex(k[3], f.u0, f.v0, c);
}

void SpriteBatch::rect(const Atlas &atlas, int index, Vec2 low, Vec2 high, Rgba c) {
    const AtlasFrame &f = atlas.frame(index);
    vertex(low, f.u0, f.v1, c);
    vertex({high.x, low.y}, f.u1, f.v1, c);
    vertex(high, f.u1, f.v0, c);
    vertex(low, f.u0, f.v1, c);
    vertex(high, f.u1, f.v0, c);
    vertex({low.x, high.y}, f.u0, f.v0, c);
}

void SpriteBatch::add(const Atlas &atlas, const Sprite &s) {
    const AtlasFrame &f = atlas.frame(s.frame);
    float cs = std::cos(s.rotation), sn = std::sin(s.rotation);
    Vec2 corners[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    Vec2 out[4];
    for (int i = 0; i < 4; ++i) {
        Vec2 local{(corners[i].x - s.pivot.x) * s.size.x, (corners[i].y - s.pivot.y) * s.size.y};
        out[i] = {s.position.x + local.x * cs - local.y * sn, s.position.y + local.x * sn + local.y * cs};
    }
    float u0 = s.flipX ? f.u1 : f.u0, u1 = s.flipX ? f.u0 : f.u1;
    float vb = s.flipY ? f.v0 : f.v1, vt = s.flipY ? f.v1 : f.v0;
    vertex(out[0], u0, vb, s.colour);
    vertex(out[1], u1, vb, s.colour);
    vertex(out[2], u1, vt, s.colour);
    vertex(out[0], u0, vb, s.colour);
    vertex(out[2], u1, vt, s.colour);
    vertex(out[3], u0, vt, s.colour);
}

void SpriteBatch::gradient(const Atlas &atlas, Vec2 low, Vec2 high, Rgba bottom, Rgba top) {
    const AtlasFrame &f = atlas.frame(atlas.white());
    float u = (f.u0 + f.u1) * 0.5f, v = (f.v0 + f.v1) * 0.5f;
    vertex(low, u, v, bottom);
    vertex({high.x, low.y}, u, v, bottom);
    vertex(high, u, v, top);
    vertex(low, u, v, bottom);
    vertex(high, u, v, top);
    vertex({low.x, high.y}, u, v, top);
}

void SpriteBatch::line(const Atlas &atlas, int index, Vec2 a, Vec2 b, float width, Rgba c) {
    Vec2 d = b - a;
    float l = length(d);
    if (l <= 0) return;
    Vec2 n{-d.y / l * width * 0.5f, d.x / l * width * 0.5f};
    quad(atlas, index, {a - n, b - n, b + n, a + n}, c);
}

void copySprites(const SpriteBatch &batch, float *out) { std::copy(batch.vertices().begin(), batch.vertices().end(), out); }

void Camera2D::clamp(float aspect) {
    float halfW = height * aspect * 0.5f, halfH = height * 0.5f;
    if (high.x - low.x > halfW * 2) centre.x = std::clamp(centre.x, low.x + halfW, high.x - halfW);
    if (high.y - low.y > halfH * 2) centre.y = std::clamp(centre.y, low.y + halfH, high.y - halfH);
}

void Camera2D::snap(Vec2 target, float aspect) {
    focus_ = target;
    floorY_ = target.y;
    ahead_ = 0;
    trauma_ = 0;
    clock_ = 0;
    centre = {target.x, target.y + follow.lookUp};
    started_ = true;
    clamp(aspect);
}

void Camera2D::track(Vec2 target, Vec2 velocity, bool grounded, float dt, float aspect) {
    if (!started_) snap(target, aspect);
    float wanted = std::clamp(velocity.x * 0.35f, -follow.lookAhead, follow.lookAhead);
    ahead_ += (wanted - ahead_) * (1 - std::exp(-dt / std::max(follow.aheadSmoothing, 1e-4f)));
    if (std::fabs(target.x - focus_.x) > follow.deadZone.x) focus_.x = target.x - std::copysign(follow.deadZone.x, target.x - focus_.x);
    if (grounded || target.y < floorY_ - follow.deadZone.y * 0.5f || target.y > floorY_ + follow.deadZone.y * 2.5f) {
        floorY_ += (target.y - floorY_) * (1 - std::exp(-dt / 0.12f));
    }
    Vec2 desired{focus_.x + ahead_, floorY_ + follow.lookUp};
    centre.x += (desired.x - centre.x) * (1 - std::exp(-dt / std::max(follow.smoothing, 1e-4f)));
    centre.y += (desired.y - centre.y) * (1 - std::exp(-dt / std::max(follow.verticalSmoothing, 1e-4f)));
    clamp(aspect);
    settle(dt);
}

void Camera2D::shake(float amount) { trauma_ = std::min(1.0f, trauma_ + amount); }

void Camera2D::settle(float dt) {
    clock_ += dt;
    trauma_ = std::max(0.0f, trauma_ - dt * 1.8f);
}

Vec2 Camera2D::shown() const {
    float k = trauma_ * trauma_ * 0.35f;
    return {centre.x + k * std::sin(clock_ * 47.0f) * std::cos(clock_ * 13.0f), centre.y + k * std::sin(clock_ * 39.0f + 1.3f)};
}

std::array<float, 6> Camera2D::transform(float aspect, Vec2 parallax, Vec2 anchor) const {
    Vec2 c = shown();
    float sx = 2.0f / (height * aspect), sy = 2.0f / height;
    Vec2 seen{c.x * parallax.x + anchor.x, c.y * parallax.y + anchor.y};
    return {sx, 0, -seen.x * sx, 0, sy, -seen.y * sy};
}

Vec2 Camera2D::viewLow(float aspect, Vec2 parallax) const {
    Vec2 c = shown();
    return {c.x * parallax.x - height * aspect * 0.5f, c.y * parallax.y - height * 0.5f};
}

Vec2 Camera2D::viewHigh(float aspect, Vec2 parallax) const {
    Vec2 c = shown();
    return {c.x * parallax.x + height * aspect * 0.5f, c.y * parallax.y + height * 0.5f};
}

Vec2 Camera2D::toWorld(Vec2 ndc, float aspect) const {
    Vec2 c = shown();
    return {c.x + ndc.x * height * aspect * 0.5f, c.y + ndc.y * height * 0.5f};
}

TileLayer::TileLayer(int c, int r, float s)
    : columns(std::max(c, 0)), rows(std::max(r, 0)), size(s), frames(static_cast<std::size_t>(columns) * rows, -1) {}

int TileLayer::at(int c, int r) const {
    if (c < 0 || r < 0 || c >= columns || r >= rows) return -1;
    return frames[static_cast<std::size_t>(r) * columns + c];
}

void TileLayer::set(int c, int r, int frame) {
    if (c < 0 || r < 0 || c >= columns || r >= rows) return;
    frames[static_cast<std::size_t>(r) * columns + c] = frame;
}

std::size_t TileLayer::draw(SpriteBatch &batch, const Atlas &atlas, Vec2 low, Vec2 high, Rgba tint) const {
    int c0 = std::max(0, static_cast<int>(std::floor(low.x / size)));
    int r0 = std::max(0, static_cast<int>(std::floor(low.y / size)));
    int c1 = std::min(columns - 1, static_cast<int>(std::floor(high.x / size)));
    int r1 = std::min(rows - 1, static_cast<int>(std::floor(high.y / size)));
    std::size_t drawn = 0;
    for (int r = r0; r <= r1; ++r) {
        for (int c = c0; c <= c1; ++c) {
            int f = at(c, r);
            if (f < 0) continue;
            float x = static_cast<float>(c) * size, y = static_cast<float>(r) * size;
            batch.quad(atlas, f, {Vec2{x, y}, Vec2{x + size, y}, Vec2{x + size, y + size}, Vec2{x, y + size}}, tint);
            ++drawn;
        }
    }
    return drawn;
}

Particles2D::Particles2D(std::size_t capacity, std::uint32_t seed) : capacity_(capacity), state_(seed ? seed : 1) {
    particles_.reserve(capacity);
}

float Particles2D::random() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return static_cast<float>(state_ >> 8) / 16777216.0f;
}

void Particles2D::emit(const Particle &p) {
    if (particles_.size() >= capacity_) particles_.erase(particles_.begin());
    particles_.push_back(p);
}

void Particles2D::burst(const Burst &b) {
    for (int i = 0; i < b.count; ++i) {
        Particle p;
        p.position = b.position;
        p.velocity = {b.velocity.x + (random() * 2 - 1) * b.spread.x, b.velocity.y + (random() * 2 - 1) * b.spread.y};
        p.life = std::max(0.05f, b.life + (random() * 2 - 1) * b.lifeSpread);
        p.size = b.size * (0.7f + 0.6f * random());
        p.endSize = b.endSize;
        p.gravity = b.gravity;
        p.drag = b.drag;
        p.spin = (random() * 2 - 1) * b.spin;
        p.rotation = random() * 6.2831853f;
        p.frame = b.frame;
        p.colour = b.colour;
        p.endColour = b.endColour;
        emit(p);
    }
}

void Particles2D::update(float dt) {
    for (Particle &p : particles_) {
        p.age += dt;
        p.velocity.y -= p.gravity * dt;
        float keep = std::exp(-p.drag * dt);
        p.velocity = p.velocity * keep;
        p.position = p.position + p.velocity * dt;
        p.rotation += p.spin * dt;
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(), [](const Particle &p) { return p.age >= p.life; }),
                     particles_.end());
}

std::size_t Particles2D::draw(SpriteBatch &batch, const Atlas &atlas) const {
    for (const Particle &p : particles_) {
        float t = std::clamp(p.age / p.life, 0.0f, 1.0f);
        Sprite s;
        s.frame = p.frame;
        s.position = p.position;
        float size = p.size + (p.endSize - p.size) * t;
        s.size = {size, size};
        s.rotation = p.rotation;
        s.colour = procedural::mix(p.colour, p.endColour, t);
        batch.add(atlas, s);
    }
    return particles_.size();
}

}
