#pragma once

#include "beast.hpp"
#include "terrain.hpp"

#include <memory>
#include <vector>

namespace jurassic {

using nvmen::Quat;

class Route {
public:
    Route() = default;
    explicit Route(const std::vector<Vec2> &points);

    float length() const;
    Vec2 at(float distance) const;
    float heading(float distance) const;
    float nearest(Vec2 place) const;

private:
    std::vector<Vec2> places_;
    float step_ = 0.5f;
};

struct Track {
    static constexpr float kRate = 30;
    std::vector<float> gone;
    std::vector<float> cycles;

    float distance(float time) const;
    float cycle(float time) const;
    float where(float cycle) const;
    float pace = 0;
};

float strideAt(const Beast &beast, float speed, float size);

struct Bearing {
    float distance = 0;
    float cycle = 0;
    float speed = 0;
    float time = 0;
    float look = 0;
    float bow = 0;
    float jaw = 0;
    float crouch = 0;
    float alarm = 0;
    float lean = 0;
};

struct Joint {
    Quat turn;
    Vec3 from;
    Vec3 to;
};

struct Step {
    int leg = 0;
    Vec3 place;
};

class Walker {
public:
    Walker(std::shared_ptr<const Beast> beast, Route route, const nvmen::procedural::Heightfield *ground, float size = 1, std::uint32_t seed = 1);

    void follow(std::shared_ptr<const Track> track) { track_ = std::move(track); }
    void pose(const Bearing &bearing);
    void skin(nvmen::render::MeshData &soft, nvmen::render::MeshData &hard) const;
    void wear(const Skinned &from, nvmen::render::MeshData &out) const;

    const Beast &beast() const { return *beast_; }
    const Route &route() const { return route_; }
    const std::vector<Joint> &joints() const { return joints_; }
    Vec3 place(int bone, Vec3 bind) const;
    Vec3 sole(int leg) const { return soles_[static_cast<std::size_t>(leg)]; }
    float strain() const { return strain_; }
    float size() const { return size_; }
    std::vector<Step> footfalls(float before, float after) const;

private:
    float where(float cycle) const;
    float contact(float cycle) const;
    float floor(Vec2 at) const;
    Vec3 print(const Leg &leg, float distance) const;
    void stand(const Leg &leg, const Bearing &bearing, float live);
    void put(int bone, Quat turn);
    void put(int bone, Quat turn, Vec3 to);

    std::shared_ptr<const Beast> beast_;
    Route route_;
    const nvmen::procedural::Heightfield *ground_ = nullptr;
    float size_ = 1;
    float shift_ = 0;
    std::shared_ptr<const Track> track_;
    std::vector<Joint> joints_;
    std::vector<Vec3> soles_;
    float strain_ = 0;
};

}
